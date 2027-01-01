"""Assign one writer per Git worktree and retain clean build directories between tasks."""

import argparse
from contextlib import closing
from dataclasses import dataclass
import json
import os
from pathlib import Path
import secrets
import sqlite3
import subprocess
import sys


def git(root, *args):
    result = subprocess.run(["git", "--no-optional-locks", *args], cwd=root,
                            capture_output=True, encoding="utf-8", errors="surrogateescape")
    if result.returncode:
        raise ValueError(result.stderr.strip() or f"git {args[0]} failed in {root}")
    return result.stdout.rstrip("\n")


@dataclass(frozen=True)
class Checkout:
    path: Path
    branch: str
    head: str
    locked: bool

    def available(self, common, *, allow_edits=False):
        if self.locked or not self.path.is_dir() or self.path.resolve() != self.path:
            return False
        top, shared, private = git(self.path, "rev-parse", "--path-format=absolute",
                                   "--show-toplevel", "--git-common-dir", "--git-dir").splitlines()
        if Path(top).resolve() != self.path or Path(shared).resolve() != common:
            return False
        operations = ("MERGE_HEAD", "CHERRY_PICK_HEAD", "REVERT_HEAD", "BISECT_START",
                      "rebase-apply", "rebase-merge", "sequencer", "index.lock")
        if any((Path(private) / name).exists() for name in operations):
            return False
        if allow_edits:
            return True
        if git(self.path, "-c", "core.fsmonitor=false", "status", "--porcelain=v1", "-z",
               "--untracked-files=normal", "--ignore-submodules=none"):
            return False
        # Status may omit local edits marked assume-unchanged or skip-worktree.
        index = git(self.path, "ls-files", "-v", "-z", "--recurse-submodules")
        return not any(item and (item[0].islower() or item[0] == "S") for item in index.split("\0"))


def worktrees(root):
    result = {}
    for record in git(root, "worktree", "list", "--porcelain", "-z").strip("\0").split("\0\0"):
        fields = {}
        for field in record.split("\0"):
            key, _, value = field.partition(" ")
            fields[key] = value
        if "bare" in fields:
            raise ValueError("A non-bare primary checkout is required.")
        path = Path(fields["worktree"])
        branch = fields.get("branch", "").removeprefix("refs/heads/")
        result[path] = Checkout(path, branch, fields["HEAD"], "locked" in fields or "prunable" in fields)
    return result


def worker_pool(primary):
    pool = primary.parent / ".worktrees" / primary.name
    if pool.resolve() != pool or pool.is_relative_to(primary):
        raise ValueError(f"Invalid worktree pool: {pool}")
    return pool


def worker_path(pool, occupied):
    number = 1
    while True:
        path = pool / f"worker-{number:02d}"
        if path not in occupied and not os.path.lexists(path):
            return path
        number += 1


def existing_checkout(root, common, trees, assignments, branch):
    for path, entry in assignments.items():
        if entry["branch"].casefold() == branch.casefold() and entry["state"] != "idle":
            if entry["state"] == "active":
                raise ValueError(f"Active writer for {branch} in {path}")
            if entry["branch"] != branch or path not in trees or trees[path].branch != branch:
                raise ValueError(f"Reconcile the paused worktree at {path} before resuming.")
    matches = [tree for tree in trees.values() if tree.branch.casefold() == branch.casefold()]
    if not matches:
        return None
    if len(matches) > 1:
        raise ValueError(f"Reconcile duplicate checkouts of {branch} before resuming.")
    tree = matches[0]
    if tree.branch != branch:
        raise ValueError(f"Use the exact task branch name: {tree.branch}")
    entry = assignments.get(tree.path)
    if entry and entry["state"] != "idle" and entry["branch"] != branch:
        raise ValueError(f"Worktree already assigned: {tree.path}")
    if tree.path != root and (not entry or entry["branch"] != branch or entry["head"] != tree.head):
        raise ValueError(f"Confirm ownership and resume from {tree.path}.")
    # Only local adoption or an explicit handoff can include uncommitted edits.
    allow_edits = tree.path == root or entry["state"] == "paused"
    if not tree.available(common, allow_edits=allow_edits):
        raise ValueError(f"Cannot claim {branch} in {tree.path}")
    return tree


def choose_checkout(root, common, pool, trees, assignments, args, commit):
    # Only the caller's checkout and previously released workers may change branches.
    for tree in sorted(trees.values(), key=lambda item: item.path != root):
        entry = assignments.get(tree.path)
        if tree.path != root and tree.path.parent != pool:
            continue
        if args.isolated and tree.path == root:
            continue
        if entry:
            if (entry["state"] != "idle" or entry["branch"] != tree.branch
                    or entry["head"] != tree.head):
                continue
        else:
            on_base = tree.branch == args.base or (not tree.branch and tree.head == commit)
            if tree.path != root or not on_base:
                continue
        if not tree.available(common):
            continue
        # A change in ignore rules could expose private files as untracked.
        if tree.head != commit and git(root, "diff", "--name-only", "--no-renames", tree.head,
                                      commit, "--", ":(glob)**/.gitignore"):
            continue
        # A pre-installation base must leave the management CLI reachable.
        helper = "tools/task_worktree.py"
        if (tree.path / helper).is_file() and not git(root, "ls-tree", commit, "--", helper):
            continue
        return tree
    return None


def task_revision(root, trees, args):
    branch = args.branch
    if branch.startswith("-") or branch.casefold() in ("head", "main", "master") or branch == args.base:
        raise ValueError("Choose a dedicated task branch.")
    git(root, "check-ref-format", f"refs/heads/{branch}")
    # On Windows the spelling in a checkout's HEAD can differ from the
    # directory containing its loose ref. Keep that checkout resumable.
    names = git(root, "for-each-ref", "--format=%(refname:lstrip=2)", "refs/heads").splitlines()
    if args.resume:
        if branch not in names and not any(tree.branch == branch for tree in trees.values()):
            raise ValueError(f"Expected an exact existing local branch: {branch}")
        return f"refs/heads/{branch}"
    parts = branch.split("/")
    for name in names:
        if name.casefold() == branch.casefold():
            raise ValueError(f"Branch already exists: {name}")
        for requested, existing in zip(parts[:-1], name.split("/")[:-1]):
            if requested.casefold() != existing.casefold():
                break
            if requested != existing:
                raise ValueError(f"Match the branch prefix spelling in {name}.")
    # A short Git revision can otherwise prefer a same-named tag.
    return f"refs/heads/{args.base}" if args.base in names else args.base


def acquire(root, common, trees, assignments, args):
    branch = args.branch
    revision = task_revision(root, trees, args)
    commit = git(root, "rev-parse", "--verify", "--end-of-options", revision + "^{commit}")
    pool = worker_pool(next(iter(trees)))
    tree = existing_checkout(root, common, trees, assignments, branch)
    if tree is None:
        tree = choose_checkout(root, common, pool, trees, assignments, args, commit)
    if tree is None:
        path = worker_path(pool, trees.keys() | assignments.keys())
        create = [] if args.resume else ["-b", branch]
        git(root, "worktree", "add", *create, str(path), branch if args.resume else commit)
    else:
        path = tree.path
        if tree.branch != branch:
            target = [branch] if args.resume else ["--no-track", "-c", branch, commit]
            git(path, "switch", "--no-overwrite-ignore", "--no-recurse-submodules", *target)
    selected = worktrees(root).get(path)
    if not selected or selected.branch != branch or selected.head != commit:
        raise ValueError(f"Branch or revision changed during allocation. Inspect {path}.")
    if (tree is None or tree.branch != branch) and not selected.available(common):
        raise ValueError(f"Inspect changes in {path} before resuming {branch} from that checkout.")
    return dict(path=str(path), branch=branch, head=commit, state="active", lease=secrets.token_hex(16))


def finish(common, trees, assignments, args):
    for path, entry in assignments.items():
        if entry["state"] == "active" and entry["lease"] == args.lease:
            tree = trees.get(path)
            pause = args.command == "pause"
            if not tree or tree.branch != entry["branch"] or not tree.available(common, allow_edits=pause):
                raise ValueError(f"Check worktree, branch, edits and index flags in {path} before {args.command}.")
            return dict(path=str(path), branch=tree.branch, head=tree.head,
                        state="paused" if pause else "idle", lease=None)
    raise ValueError("Unknown or expired lease.")


def assign(db, root, common, args):
    # Serialize selection and Git updates across linked worktrees. A process exit
    # releases the SQLite lock. A completed lease survives until pause or release.
    db.execute("BEGIN IMMEDIATE")
    db.execute("""CREATE TABLE IF NOT EXISTS assignments (
                   path TEXT PRIMARY KEY, branch TEXT, head TEXT, state TEXT, lease TEXT)""")
    assignments = {Path(row["path"]): dict(row) for row in db.execute("SELECT * FROM assignments")}
    if args.command == "status":
        active = sum(row["state"] == "active" for row in assignments.values())
        cpus = os.cpu_count() or 1
        return dict(active=active, jobs=max(1, cpus // max(1, active)), worktrees=list(assignments.values()))
    trees = worktrees(root)
    if root not in trees:
        raise ValueError("Run from the root of a registered worktree.")
    if args.command == "acquire":
        entry = acquire(root, common, trees, assignments, args)
    else:
        entry = finish(common, trees, assignments, args)
    db.execute("""INSERT OR REPLACE INTO assignments (path, branch, head, state, lease)
                  VALUES (:path, :branch, :head, :state, :lease)""", entry)
    return entry


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    start = commands.add_parser("acquire", help="Claim a branch and return its path and lease as JSON.")
    start.add_argument("branch")
    mode = start.add_mutually_exclusive_group(required=True)
    mode.add_argument("--base", help="Start a new task at this revision.")
    mode.add_argument("--resume", action="store_true", help="Resume an existing local task branch.")
    start.add_argument("--isolated", action="store_true", help="Leave the calling checkout in place.")
    for command, help_text in (("pause", "Reserve unfinished work for handoff."),
                               ("release", "Make a clean checkout reusable.")):
        commands.add_parser(command, help=help_text).add_argument("lease")
    commands.add_parser("status", help="Show local leases and suggested parallel build jobs per writer.")
    args = parser.parse_args()
    if args.command == "acquire" and args.isolated and args.resume:
        parser.error("--isolated requires --base")
    try:
        if any(key in os.environ for key in ("GIT_DIR", "GIT_WORK_TREE", "GIT_COMMON_DIR", "GIT_INDEX_FILE")):
            raise ValueError("Remove Git directory and index overrides before assigning worktrees.")
        root = Path.cwd().resolve()
        common = Path(git(root, "rev-parse", "--path-format=absolute", "--git-common-dir")).resolve()
        with closing(sqlite3.connect(common / "agent-worktrees.sqlite", timeout=60)) as db:
            db.row_factory = sqlite3.Row
            with db:
                result = assign(db, root, common, args)
        print(json.dumps(result))
        return 0
    except (OSError, ValueError, sqlite3.Error) as error:
        print(f"Worktree assignment failed: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
