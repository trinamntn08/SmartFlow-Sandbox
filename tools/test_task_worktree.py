"""Exercise the agent worktree lifecycle through the CLI in disposable repositories."""

import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


CLI = [sys.executable, "-B", str(Path(__file__).with_name("task_worktree.py").resolve())]


def git(root, *args):
    return subprocess.run(
        ["git", "-c", "user.name=Fixture", "-c", "user.email=fixture@example.invalid",
         "-c", "commit.gpgsign=false", "-c", "core.autocrlf=false", *args],
        cwd=root, check=True, capture_output=True, encoding="utf-8").stdout.strip()


class TaskWorktrees(unittest.TestCase):
    def setUp(self):
        self.root = Path(self.enterContext(tempfile.TemporaryDirectory())).resolve() / "my project"
        self.root.mkdir()
        git(self.root, "init", "-q", "-b", "main")
        git(self.root, "config", "core.autocrlf", "false")
        (self.root / ".gitignore").write_bytes(b"build/\n.env\n")
        (self.root / "source").write_bytes(b"base\n")
        git(self.root, "add", ".")
        git(self.root, "commit", "-qm", "base")
        self.base = git(self.root, "rev-parse", "HEAD")

    def cli(self, *args, root=None, fails=False):
        result = subprocess.run([*CLI, *args], cwd=root or self.root, capture_output=True,
                                encoding="utf-8", timeout=60)
        self.assertNotIn("Traceback", result.stderr)
        self.assertEqual(result.returncode == 0, not fails, result.stderr + result.stdout)
        return result.stderr if fails else json.loads(result.stdout)

    def test_sequential_branches_keep_build_and_start_at_requested_base(self):
        first = self.cli("acquire", "task/first", "--base", "main")
        self.assertEqual(Path(first["path"]), self.root)
        build = self.root / "build"
        build.mkdir()
        (build / "library.obj").write_bytes(b"compiled")
        git(self.root, "commit", "--allow-empty", "-qm", "first")
        tip = git(self.root, "rev-parse", "HEAD")
        self.cli("release", first["lease"])
        second = self.cli("acquire", "task/next", "--base", "main")
        self.assertEqual(Path(second["path"]), self.root)
        self.assertEqual(git(self.root, "branch", "--show-current"), "task/next")
        self.assertEqual(git(self.root, "rev-parse", "HEAD"), self.base)
        self.assertEqual(git(self.root, "rev-parse", "task/first"), tip)
        self.assertEqual((build / "library.obj").read_bytes(), b"compiled")
        self.cli("release", first["lease"], fails=True)
        self.cli("release", second["lease"])
        self.cli("acquire", "task/first", "--resume")
        self.assertEqual(git(self.root, "rev-parse", "HEAD"), tip)

    def test_local_branch_takes_precedence_over_same_named_tag(self):
        git(self.root, "tag", "main")
        git(self.root, "commit", "--allow-empty", "-qm", "new main")
        tip = git(self.root, "rev-parse", "HEAD")
        task = self.cli("acquire", "task/change", "--base", "main")
        self.assertEqual(task["head"], tip)
        self.assertEqual(git(task["path"], "rev-parse", "HEAD"), tip)

    def test_new_ignore_rules_keep_private_build_outputs_in_previous_checkout(self):
        git(self.root, "switch", "-c", "different-rules")
        (self.root / ".gitignore").write_bytes(b".env\n")
        git(self.root, "commit", "-qam", "different build path")
        git(self.root, "switch", "main")
        first = self.cli("acquire", "task/first", "--base", "main")
        (self.root / "build").mkdir()
        artifact = self.root / "build/library.obj"
        artifact.write_bytes(b"compiled")
        self.cli("release", first["lease"])
        second = self.cli("acquire", "task/next", "--base", "different-rules")
        self.assertEqual(git(second["path"], "status", "--porcelain"), "")
        self.assertEqual(git(self.root, "status", "--porcelain"), "")
        self.assertEqual(artifact.read_bytes(), b"compiled")
        self.cli("release", second["lease"])

    def test_simultaneous_writers_and_recycled_worker(self):
        with subprocess.Popen([*CLI, "acquire", "task/a", "--base", "main"], cwd=self.root,
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE) as process:
            other = self.cli("acquire", "task/b", "--base", "main")
            output, error = process.communicate(timeout=60)
            self.assertEqual(process.returncode, 0, error)
        assignments = [json.loads(output), other]
        self.assertEqual(len({entry["path"] for entry in assignments}), 2)
        worker, = [entry for entry in assignments if Path(entry["path"]) != self.root]
        path = Path(worker["path"])
        self.assertTrue(path.is_relative_to(self.root.parent / ".worktrees"))
        for item in assignments:
            self.assertEqual(git(item["path"], "branch", "--show-current"), item["branch"])
        self.assertEqual(self.cli("status", root=path)["active"], 2)
        self.cli("acquire", worker["branch"], "--resume", fails=True)
        self.cli("release", worker["lease"], root=path)
        recycled = self.cli("acquire", "task/c", "--base", "main")
        self.assertEqual(Path(recycled["path"]), path)
        self.assertEqual(git(path, "rev-parse", "HEAD"), self.base)

    def test_dirty_handoff_and_duplicate_claim(self):
        task = self.cli("acquire", "task/changes", "--base", "main")
        (self.root / "source").write_bytes(b"staged")
        git(self.root, "add", "source")
        (self.root / "source").write_bytes(b"unstaged")
        (self.root / "extra").write_bytes(b"untracked")
        self.cli("release", task["lease"], fails=True)
        self.cli("acquire", task["branch"], "--resume", fails=True)
        self.cli("pause", task["lease"])
        other = self.cli("acquire", "task/other", "--base", "main")
        self.assertNotEqual(Path(other["path"]), self.root)
        resumed = self.cli("acquire", task["branch"], "--resume", root=Path(other["path"]))
        self.assertEqual(Path(resumed["path"]), self.root)
        self.assertNotEqual(resumed["lease"], task["lease"])
        self.assertEqual(git(self.root, "show", ":source"), "staged")
        self.assertEqual((self.root / "source").read_bytes(), b"unstaged")
        self.assertEqual((self.root / "extra").read_bytes(), b"untracked")
        self.cli("pause", task["lease"], fails=True)
        self.cli("release", task["lease"], fails=True)
        self.cli("acquire", task["branch"], "--resume", fails=True)
        self.cli("pause", resumed["lease"])

    def test_only_caller_can_adopt_an_unmanaged_checkout(self):
        foreign = self.root.parent / "other"
        git(self.root, "worktree", "add", "-qb", "existing", str(foreign))
        (foreign / "extra").write_bytes(b"unfinished")
        self.cli("acquire", "existing", "--resume", fails=True)
        self.assertEqual(self.cli("status")["active"], 0)
        claimed = self.cli("acquire", "existing", "--resume", root=foreign)
        self.assertEqual(Path(claimed["path"]), foreign)
        self.assertEqual((foreign / "extra").read_bytes(), b"unfinished")

    def test_branch_case_aliases_are_rejected_before_switching(self):
        task = self.cli("acquire", "task/example", "--base", "main")
        for alias in ("TASK/EXAMPLE", "MAIN"):
            self.cli("acquire", alias, "--resume", fails=True)
            self.cli("acquire", alias, "--base", "main", fails=True)
        self.assertEqual(git(self.root, "worktree", "list", "--porcelain").count("worktree "), 1)
        self.assertEqual(self.cli("status")["active"], 1)
        self.cli("release", task["lease"])

    def test_remote_resume_checks_edits_and_tip_after_release(self):
        task = self.cli("acquire", "task/worker", "--base", "main", "--isolated")
        path = Path(task["path"])
        self.cli("release", task["lease"])
        (path / "source").write_bytes(b"later edit")
        self.cli("acquire", task["branch"], "--resume", fails=True)
        git(path, "commit", "-qam", "external commit")
        self.cli("acquire", task["branch"], "--resume", fails=True)
        self.assertEqual(self.cli("status")["active"], 0)
        self.assertEqual((path / "source").read_bytes(), b"later edit")
        self.cli("acquire", task["branch"], "--resume", root=path)

    def test_hidden_tracked_edits_block_release_and_remote_reuse(self):
        task = self.cli("acquire", "task/hidden", "--base", "main", "--isolated")
        path = Path(task["path"])
        git(path, "update-index", "--assume-unchanged", "source")
        (path / "source").write_bytes(b"hidden")
        self.assertEqual(git(path, "status", "--porcelain"), "")
        self.cli("release", task["lease"], fails=True)
        git(path, "update-index", "--no-assume-unchanged", "source")
        (path / "source").write_bytes(b"base\n")
        self.cli("release", task["lease"])
        git(path, "update-index", "--skip-worktree", "source")
        (path / "source").write_bytes(b"hidden again")
        self.cli("acquire", task["branch"], "--resume", fails=True)
        other = self.cli("acquire", "task/other", "--base", "main", "--isolated")
        self.assertNotEqual(Path(other["path"]), path)
        self.assertEqual((path / "source").read_bytes(), b"hidden again")

    def test_submodule_hidden_edit_blocks_release(self):
        dependency = self.root.parent / "dep"
        git(self.root, "clone", "-q", "--local", str(self.root), str(dependency))
        git(self.root, "-c", "protocol.file.allow=always", "submodule", "add", "-q", str(dependency), "dep")
        git(self.root, "commit", "-qm", "add submodule")
        task = self.cli("acquire", "task/module", "--base", "main")
        module = self.root / "dep"
        git(module, "update-index", "--assume-unchanged", "source")
        (module / "source").write_bytes(b"local dependency")
        self.assertEqual(git(self.root, "status", "--porcelain"), "")
        self.cli("release", task["lease"], fails=True)
        self.assertEqual((module / "source").read_bytes(), b"local dependency")

    def test_duplicated_branch_cannot_redirect_a_paused_handoff(self):
        task = self.cli("acquire", "task/shared", "--base", "main", "--isolated")
        path = Path(task["path"])
        (path / "source").write_bytes(b"pending")
        self.cli("pause", task["lease"])
        git(self.root, "switch", "--ignore-other-worktrees", task["branch"])
        self.cli("acquire", task["branch"], "--resume", fails=True)
        git(self.root, "switch", "main")
        resumed = self.cli("acquire", task["branch"], "--resume")
        self.assertEqual(Path(resumed["path"]), path)
        self.assertEqual((path / "source").read_bytes(), b"pending")

    def test_branch_directory_case_is_consistent_across_handoffs(self):
        first = self.cli("acquire", "task/ui/first", "--base", "main")
        self.cli("release", first["lease"])
        self.cli("acquire", "task/UI/second", "--base", "main", fails=True)
        second = self.cli("acquire", "task/ui/second", "--base", "main")
        self.cli("pause", second["lease"])
        resumed = self.cli("acquire", second["branch"], "--resume")
        self.assertEqual(resumed["branch"], "task/ui/second")
        self.cli("release", resumed["lease"])
        git(self.root, "switch", "-c", "TASK/ui/external")
        adopted = self.cli("acquire", "TASK/ui/external", "--resume")
        self.cli("pause", adopted["lease"])
        self.cli("acquire", adopted["branch"], "--resume")

    def test_older_base_keeps_the_installed_helper_available(self):
        installed = self.root / "tools/task_worktree.py"
        installed.parent.mkdir()
        shutil.copyfile(CLI[-1], installed)
        git(self.root, "add", "tools/task_worktree.py")
        git(self.root, "commit", "-qm", "install")
        first = self.cli("acquire", "task/first", "--base", "main")
        self.cli("release", first["lease"])
        cli = [sys.executable, "-B", "tools/task_worktree.py"]
        result = subprocess.check_output([*cli, "acquire", "task/legacy", "--base", self.base], cwd=self.root)
        legacy = json.loads(result)
        self.assertTrue(installed.is_file())
        self.assertNotEqual(Path(legacy["path"]), self.root)
        self.assertEqual(git(legacy["path"], "rev-parse", "HEAD"), self.base)
        subprocess.check_output([*cli, "release", legacy["lease"]], cwd=self.root)

    def test_duplicate_writers_cannot_claim_the_same_branch(self):
        args = ["acquire", "task/race", "--base", "main"]
        with subprocess.Popen([*CLI, *args], cwd=self.root, stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE) as process:
            other = subprocess.run([*CLI, *args], cwd=self.root, capture_output=True, timeout=60)
            output, error = process.communicate(timeout=60)
            self.assertEqual(sorted([other.returncode, process.returncode]), [0, 1], (other.stderr, error))
        winner = json.loads(output or other.stdout)
        self.assertEqual(self.cli("status")["active"], 1)
        self.assertEqual(git(self.root, "worktree", "list", "--porcelain").count("worktree "), 1)
        self.cli("release", winner["lease"])
        self.cli("acquire", "task/race", "--resume")

    def test_released_checkout_with_an_index_lock_or_new_edits_is_skipped(self):
        first = self.cli("acquire", "task/first", "--base", "main")
        self.cli("release", first["lease"])
        lock = self.root / ".git/index.lock"
        lock.touch()
        second = self.cli("acquire", "task/second", "--base", "main")
        self.assertNotEqual(Path(second["path"]), self.root)
        lock.unlink()
        (self.root / "source").write_bytes(b"new local changes")
        git(self.root, "add", "source")
        third = self.cli("acquire", "task/third", "--base", "main")
        self.assertNotEqual(Path(third["path"]), self.root)
        self.assertEqual(git(self.root, "show", ":source"), "new local changes")
        self.assertEqual(git(self.root, "branch", "--show-current"), "task/first")

    def test_skip_external_dirty_locked_and_changed_checkouts(self):
        foreign = self.root.parent / "other"
        git(self.root, "worktree", "add", "-qb", "someone", str(foreign))
        (self.root / "untracked").write_bytes(b"local")
        task = self.cli("acquire", "task/a", "--base", "main")
        path = Path(task["path"])
        self.assertNotIn(path, (foreign, self.root))
        self.cli("release", task["lease"])
        git(path, "switch", "-c", "external")
        another = self.cli("acquire", "task/b", "--base", "main")
        self.assertNotIn(Path(another["path"]), (foreign, self.root, path))
        self.cli("release", another["lease"])
        git(self.root, "worktree", "lock", another["path"])
        third = self.cli("acquire", "task/c", "--base", "main")
        self.assertNotIn(Path(third["path"]), (foreign, self.root, path, Path(another["path"])))
        self.assertEqual(git(path, "branch", "--show-current"), "external")
        self.assertEqual((self.root / "untracked").read_bytes(), b"local")

    def test_reject_unsafe_requests_and_ignored_file_collision(self):
        git(self.root, "switch", "-c", "incoming")
        (self.root / ".env").write_bytes(b"tracked")
        git(self.root, "add", "-f", ".env")
        git(self.root, "commit", "-qm", "add file")
        git(self.root, "switch", "main")
        (self.root / ".env").write_bytes(b"local")
        for branch, base in (("bad..branch", "main"), ("incoming", "main"), ("task/x", "absent")):
            self.cli("acquire", branch, "--base", base, fails=True)
        first = self.cli("acquire", "task/first", "--base", "main")
        self.cli("release", first["lease"])
        self.cli("acquire", "task/conflict", "--base", "incoming", fails=True)
        self.assertEqual((self.root / ".env").read_bytes(), b"local")
        self.assertEqual(git(self.root, "branch", "--show-current"), "task/first")
        self.assertEqual(self.cli("status")["active"], 0)

    def test_isolation_and_existing_client_checkout(self):
        isolated = self.cli("acquire", "task/exp", "--base", "main", "--isolated")
        self.assertNotEqual(Path(isolated["path"]), self.root)
        self.assertEqual(git(self.root, "branch", "--show-current"), "main")
        git(self.root, "switch", "-c", "client/assigned")
        task = self.cli("acquire", "client/assigned", "--resume")
        self.assertEqual(Path(task["path"]), self.root)
        git(self.root, "switch", "main")
        self.cli("release", task["lease"], fails=True)
        self.assertEqual(self.cli("status")["active"], 2)


if __name__ == "__main__":
    unittest.main()
