"""Generate client-specific roles and workflows for one or more repositories."""

import argparse
from itertools import chain
import json
from pathlib import Path
import re
import secrets
import stat
import sys
import tomllib


SOURCE = Path(__file__).resolve().parent
READ_ONLY_ROLES = {"tester", "reviewer"}
ROLES = {"developer"} | READ_ONLY_ROLES
RETIRED_READ_ONLY_ROLES = {"domain-tester", "ui-tester", "change-reviewer"}
SKILLS = {"explain.md", "implement.md", "orchestrate.md", "review.md", "test.md"}
RETIRED_SKILLS = {"deliver-feature", "review-change", "tdd"}
SHARED_FILES = {
    ".clang-format", ".codex/config.toml", "CLAUDE.md", "GEMINI.md",
    "docs/agents/workflow.md", "docs/agents/handoff_template.md",
    "docs/agents/ui.md", "docs/agents/data.md", "docs/agents/testing.md",
}
# Other projects get exact copies of these tools and their tests.
SHARED_SCRIPTS = (
    "render_architecture.py", "test_render_architecture.py",
    "check_agents.py", "test_check_agents.py", "run_read_only.py", "test_run_read_only.py",
    "review_git.py", "test_review_git.py",
    "task_worktree.py", "test_task_worktree.py",
    "agent_usage.py", "test_agent_usage.py", "test_codex_usage.py",
)
# Claude ignores a hook that fails with any code except 2, so turn every failure into a refusal.
COMMAND_GUARD = {"PreToolUse": [{"matcher": "Bash", "hooks": [{
    "type": "command", "command": 'python "$CLAUDE_PROJECT_DIR/tools/review_git.py" || exit 2'}]}]}
SLUG = re.compile(r"[a-z0-9]+(?:-[a-z0-9]+)*")
TOKEN = re.compile(r"{{(slug|project|checks|git)}}")
# Keep role text compatible with both TOML and single-line YAML frontmatter.
INVALID_TEXT = re.compile(r"[\x00-\x08\x0b-\x1f\x7f-\x9f\u2028\u2029\ufffe\uffff]")


def check_sources(label, actual, expected):
    if actual != expected:
        raise ValueError(f"{label}: missing {sorted(expected - actual)}, unexpected {sorted(actual - expected)}")


def quote(value):
    return json.dumps(value, ensure_ascii=False, separators=(",", ":"))


def role_files(name, description, body, slug):
    """Choose the permissions of a role and render its client profiles."""
    writer = name == "developer"
    antigravity = dict(subagent=True, mainAgent=False)
    if writer:
        claude = dict(tools="Read, Edit, Write, Bash, Glob, Grep, WebFetch, WebSearch")
        antigravity["tools"] = ["read_file", "edit_file", "write_file", "run_command", "manage_task", "search_web"]
    else:
        claude = dict(tools="Read, Glob, Grep, Bash", hooks=COMMAND_GUARD)
        antigravity.update(excludeDefaultComponents=True, tools=[
            "read_file", "grep_search", "find_by_name", "list_dir", "send_message"])
    yield from profile_files(name, description, body, slug, writer, claude, antigravity)


def profile_files(name, description, body, slug, writer, claude, antigravity):
    if not SLUG.fullmatch(name):
        raise ValueError(f"Invalid role name: {name}")
    # Restricted Codex profiles must only be loaded by the read-only launcher.
    directory = "agents" if writer else "read-only"
    escaped = body.replace("\\", "\\\\").replace('"', '\\"')
    yield f".codex/{directory}/{name}.toml", (
        f'name = {quote(name)}\ndescription = {quote(description)}\n\n'
        f'developer_instructions = """\n{escaped}\n"""\n')
    clients = {
        f".agents/plugins/{slug}": antigravity,
        ".claude": claude,
    }
    for directory, fields in clients.items():
        metadata = dict(name=name, description=description, **fields)
        header = "\n".join(f"{key}: {quote(value)}" for key, value in metadata.items())
        yield f"{directory}/agents/{name}.md", f"---\n{header}\n---\n\n{body}\n"


def update_guide(path, section):
    # Keep local instructions byte-for-byte, including Windows line endings.
    text = path.read_bytes().decode("utf-8")
    start = "<!-- shared-agents:start -->"
    end = "<!-- shared-agents:end -->"
    block = re.search(rf"^{start}(\r?\n)(.*?)^{end}\r?$", text, re.MULTILINE | re.DOTALL)
    if not block or text.count(start) != 1 or text.count(end) != 1:
        raise ValueError(f"{path}: expected one pair of shared-agents markers on separate lines")
    newline = block[1]
    replacement = section.rstrip().replace("\n", newline) + newline
    return text[:block.start(2)] + replacement + text[block.end(2):]


def render(root, *, allow_retired=False):
    settings = root / "docs/agents/project.toml"
    project = tomllib.loads(settings.read_text(encoding="utf-8"))
    for key in ("slug", "checks", "git", "project"):
        value = project.get(key)
        pattern = r'[^"\\\r\n]+' if key == "project" else SLUG
        if (not isinstance(value, str) or not re.fullmatch(pattern, value)
                or not value.strip() or INVALID_TEXT.search(value)):
            raise ValueError(f"{settings}: invalid or missing {key}")
    slug = project["slug"]
    retired = [root / client / "skills" / f"{slug}-{name}" / "SKILL.md"
               for client in (".agents", ".claude") for name in sorted(RETIRED_SKILLS)]
    stale = [str(path) for path in retired if path.exists() or path.is_symlink()]
    if stale and not allow_retired:
        raise ValueError("Review and retire obsolete skills manually:\n" + "\n".join(stale))

    def expand(text):
        return TOKEN.sub(lambda match: project[match[1]], text)

    def template(path):
        return expand(path.read_text(encoding="utf-8"))

    yield "AGENTS.md", update_guide(root / "AGENTS.md", template(SOURCE / "roles.md"))
    roles = tomllib.loads((SOURCE / "roles.toml").read_text(encoding="utf-8"))
    check_sources("roles.toml", set(roles), ROLES)
    for name, role in roles.items():
        if not isinstance(role, dict) or set(role) != {"description", "instructions"}:
            raise ValueError(f"roles.toml: expected only description and instructions for {name}")
        for field, value in role.items():
            if not isinstance(value, str) or not value.strip() or INVALID_TEXT.search(value):
                raise ValueError(f"roles.toml: invalid {field} for {name}")
        yield from role_files(name, expand(role["description"]), expand(role["instructions"]).strip(), slug)

    skills = sorted((SOURCE / "skills").glob("*.md"))
    check_sources("skills", {path.name for path in skills}, SKILLS)
    for path in skills:
        name = f"{slug}-{path.stem}"
        skill = template(path)
        header, separator, _ = skill.partition("\n---\n")
        if not separator or not header.startswith("---\n") or f'name: "{name}"' not in header.splitlines():
            raise ValueError(f"{path}: expected skill named {name}")
        # Claude reads .claude/skills. Both folders have the same depth, so relative links work in each.
        for client in (".agents", ".claude"):
            yield f"{client}/skills/{name}/SKILL.md", skill

    files = SOURCE / "files"
    templates = {path.relative_to(files).as_posix() for path in files.rglob("*")
                 if path.is_file() and "__pycache__" not in path.relative_to(files).parts and path.suffix != ".pyc"}
    check_sources("files", templates, {name + ".in" for name in SHARED_FILES})
    for relative in sorted(SHARED_FILES):
        yield relative, template(files / (relative + ".in"))
    for name in SHARED_SCRIPTS:
        yield f"tools/{name}", (SOURCE.parent / name).read_text(encoding="utf-8")


def is_restricted_plugin_role(path):
    """Recognize previous role files even after a plugin or file rename."""
    restricted = READ_ONLY_ROLES | RETIRED_READ_ONLY_ROLES | {"graph-tester", "workspace-tester"}
    if path.stem.casefold() in restricted:
        return True
    text = path.read_text(encoding="utf-8-sig", errors="replace")
    if not text.startswith("---\n"):
        return False
    header = text[4:].partition("\n---\n")[0]
    names = re.findall(r"""^name[ \t]*:[ \t]*['"]?([\w-]+)['"]?[ \t]*(?:#.*)?$""", header, re.M)
    return any(name.casefold() in restricted for name in names)


def has_project_style(root):
    """Keep either clang-format filename local, even after a default was installed."""
    found = False
    for path in (root / ".clang-format", root / "_clang-format"):
        try:
            info = path.lstat()
        except FileNotFoundError:
            continue
        if not stat.S_ISREG(info.st_mode) or info.st_nlink > 1 or path.resolve() != path:
            raise ValueError(f"Invalid or redirected style file: {path}")
        found = True
    return found


def differences(root, extra=()):
    destinations = {root / "docs/agents/project.toml"}
    role_directories = set()
    for relative, expected in chain(render(root), extra):
        path = root / relative
        if path in destinations:
            raise ValueError(f"Conflicting generator targets: {path}")
        destinations.add(path)
        if relative == ".clang-format" and has_project_style(root):
            continue
        if path.stem in ROLES:
            role_directories.add((path.parent, path.suffix))
        if path.resolve() != path or (path.exists() and path.stat().st_nlink > 1):
            raise ValueError(f"Refusing redirected output: {path}")
        for parent in path.parents:
            if parent == root:
                break
            if parent.exists() and not parent.is_dir():
                raise ValueError(f"Output directory is a file: {parent}")
        actual = path.read_bytes().decode("utf-8") if path.exists() else None
        if actual is None or actual.replace("\r\n", "\n") != expected.replace("\r\n", "\n"):
            yield path, expected
    # Old or renamed files can register a second agent with broader permissions.
    unexpected = [path for directory, suffix in role_directories
                  for path in directory.rglob("*" + suffix) if path not in destinations]
    for directory in (root / ".agents/plugins").glob("*/agents"):
        if (directory, ".md") not in role_directories:
            unexpected.extend(path for path in directory.rglob("*.md")
                              if path.is_file() and is_restricted_plugin_role(path))
    if unexpected:
        paths = "\n".join(map(str, sorted(unexpected)))
        raise ValueError("Review and remove unexpected role files manually:\n" + paths)


def replace_file(path, data):
    """Keep the previous file intact until a complete replacement is closed."""
    path.parent.mkdir(parents=True, exist_ok=True)
    mode = stat.S_IMODE(path.stat().st_mode) if path.exists() else None
    # Replacing a read-only file can succeed on POSIX and leak a read-only temporary on Windows.
    if mode is not None and not mode & 0o222:
        raise PermissionError(f"Refusing to replace read-only file: {path}")
    temporary = path.with_name(f".{path.name}.{secrets.token_hex(8)}.tmp")
    stream = temporary.open("xb")
    try:
        with stream:
            if mode is not None:
                temporary.chmod(mode)
            if stream.write(data) != len(data):
                raise OSError(f"Short write for {path}")
        temporary.replace(path)
    except BaseException:
        temporary.unlink(missing_ok=True)
        raise


def process_changes(projects, write):
    """Apply prevalidated changes in order, or just list the pending files."""
    for current, changes in enumerate(projects.values()):
        try:
            for path, expected in changes:
                print(path)
                if write:
                    replace_file(path, expected.encode("utf-8"))
        except (OSError, KeyboardInterrupt):
            if write:
                for index, project in enumerate(projects):
                    state = "Completed" if index < current else "Incomplete" if index == current else "Pending"
                    print(f"{state}: {project}", file=sys.stderr)
            raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="Report stale files without writing them")
    parser.add_argument("roots", nargs="*", type=Path, default=[SOURCE.parents[1]])
    args = parser.parse_args()
    try:
        # Validate all inputs and destinations before writing to any project.
        projects = {root: list(differences(root)) for root in dict.fromkeys(p.resolve() for p in args.roots)}
        # Only sync can authorize new destinations and update the release lock.
        for root in projects:
            lock = root / "docs/agents/template.lock.toml"
            if lock.exists() or lock.is_symlink():
                # The verifier uses the generator's inventory. Load it only for pinned projects.
                sys.dont_write_bytecode = True
                import verify
                verify.check_lock(root)
        process_changes(projects, not args.check)
    except (OSError, ValueError, KeyError) as error:
        print(f"Agent generation failed: {error}", file=sys.stderr)
        return 1
    return int(args.check and any(projects.values()))


if __name__ == "__main__":
    sys.exit(main())
