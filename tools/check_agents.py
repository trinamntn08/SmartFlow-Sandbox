"""Check the project agent setup with Python 3.11+."""

from fnmatch import fnmatchcase
import json
from os.path import normpath
from pathlib import Path
import re
import subprocess
import sys
from urllib.parse import unquote, urlsplit

if sys.version_info < (3, 11):
    raise SystemExit("Agent setup checks require Python 3.11+.")

import tomllib


ROOT = Path(__file__).resolve().parents[1]
READ_ONLY_ROLES = {"tester", "reviewer"}
RESTRICTED_NAMES = READ_ONLY_ROLES | {
    "domain-tester", "ui-tester", "change-reviewer", "graph-tester", "workspace-tester",
}
ROLE_WORKFLOWS = {"developer": "implement", "tester": "test", "reviewer": "review"}
ROLES = set(ROLE_WORKFLOWS)
SLUG = tomllib.loads((ROOT / "docs/agents/project.toml").read_text(encoding="utf-8"))["slug"]
SKILL_LINKS = {label: f"{SLUG}-{label}" for label in (*ROLE_WORKFLOWS.values(), "explain", "orchestrate")}
SKILLS = set(SKILL_LINKS.values())
RETIRED_SKILLS = {f"{SLUG}-{suffix}" for suffix in ("tdd", "deliver-feature", "review-change")}
PLUGIN = Path(".agents/plugins") / SLUG
CLIENTS = {
    "antigravity": PLUGIN / "agents",
    "claude": Path(".claude/agents"),
}
SKILL_DIRS = (Path(".agents/skills"), Path(".claude/skills"))
AGENT_DOC_DIRS = (*CLIENTS.values(), *(folder / name for folder in SKILL_DIRS for name in SKILLS))
# Keep this policy independent of the renderer so a broadened tool list fails CI.
READ_ONLY_TOOLS = {
    "antigravity": {"read_file", "grep_search", "find_by_name", "list_dir", "send_message"},
    "claude": {"Read", "Glob", "Grep", "Bash"},
}
# Bash is only read-only behind this hook. Claude lets a call through when a hook fails with any code except 2.
COMMAND_GUARD = {"PreToolUse": [{"matcher": "Bash", "hooks": [{
    "type": "command", "command": 'python "$CLAUDE_PROJECT_DIR/tools/review_git.py" || exit 2'}]}]}
LINK = re.compile(r"\[([^\]]+)\]\(([^)]+)\)")
SOURCE_NAME = re.compile(r"[\w.*?/-]+\.(?:cpp|css|h|html|json|md|mjs|pdf|py|toml|tsx?|txt|ya?ml)", re.IGNORECASE)
FENCED_BLOCK = re.compile(r"^ {0,3}(`{3,}|~{3,})[^\n]*\n.*?^ {0,3}\1[ \t]*$",
                          re.MULTILINE | re.DOTALL)


def require(condition, message):
    if not condition:
        raise ValueError(message)


def read_frontmatter(path):
    """Our YAML frontmatter intentionally uses single-line JSON values."""
    text = path.read_text(encoding="utf-8")
    require(text.startswith("---\n"), f"{path}: missing frontmatter")
    header, separator, body = text[4:].partition("\n---\n")
    require(separator, f"{path}: unterminated frontmatter")
    metadata = {}
    for line in header.splitlines():
        key, separator, value = line.partition(":")
        require(separator and key not in metadata, f"{path}: invalid/duplicate key {key}")
        metadata[key] = json.loads(value.strip())
    for key in ("name", "description"):
        require(isinstance(metadata.get(key), str) and metadata[key], f"{path}: missing {key}")
    return metadata, body.strip()


def check_names(label, actual, expected):
    require(actual == expected,
            f"{label}: missing {sorted(expected - actual)}, unexpected {sorted(actual - expected)}")


def link_targets(markdown):
    return [target for _, target in LINK.findall(markdown)]


def codex_path(name):
    directory = "read-only" if name in READ_ONLY_ROLES else "agents"
    return Path(".codex") / directory / f"{name}.toml"


def role_names(directory, suffix):
    return {path.relative_to(directory).with_suffix("").as_posix()
            for path in directory.rglob("*" + suffix)}


def is_restricted_plugin_role(path):
    """Recognize previous role files even after a plugin or file rename."""
    if path.stem.casefold() in RESTRICTED_NAMES:
        return True
    text = path.read_text(encoding="utf-8-sig", errors="replace")
    if not text.startswith("---\n"):
        return False
    header = text[4:].partition("\n---\n")[0]
    names = re.findall(r"""^name[ \t]*:[ \t]*['"]?([\w-]+)['"]?[ \t]*(?:#.*)?$""", header, re.M)
    return any(name.casefold() in RESTRICTED_NAMES for name in names)


def check_roles():
    for directory, expected in (("agents", ROLES - READ_ONLY_ROLES), ("read-only", READ_ONLY_ROLES)):
        names = role_names(ROOT / ".codex" / directory, ".toml")
        check_names(f"Codex {directory}", names, expected)
    for client, directory in CLIENTS.items():
        check_names(f"{client} roles", role_names(ROOT / directory, ".md"), ROLES)
    for directory in (ROOT / ".agents/plugins").glob("*/agents"):
        if directory != ROOT / CLIENTS["antigravity"]:
            for path in directory.rglob("*.md"):
                if path.is_file() and is_restricted_plugin_role(path):
                    raise ValueError(f"{path}: duplicate restricted role in another Antigravity plugin")
    for name in sorted(ROLES):
        path = ROOT / codex_path(name)
        source = tomllib.loads(path.read_text(encoding="utf-8"))
        require(set(source) == {"name", "description", "developer_instructions"},
                f"{path}: expected only name, description and developer_instructions")
        require(source["name"] == name, f"{path}: role name must match filename")
        for field in ("description", "developer_instructions"):
            require(isinstance(source[field], str) and source[field].strip(), f"{path}: invalid {field}")
        instructions = source["developer_instructions"].strip()
        skill = SKILL_LINKS[ROLE_WORKFLOWS[name]]
        require(f".agents/skills/{skill}/SKILL.md" in instructions,
                f"{name}: missing instructions for {skill}")
        if name in READ_ONLY_ROLES:
            require("Decline if you contributed" in instructions, f"{name}: missing contributor exclusion")
        for client, directory in CLIENTS.items():
            path = ROOT / directory / f"{name}.md"
            metadata, body = read_frontmatter(path)
            require(all(metadata[key] == source[key] for key in ("name", "description")),
                    f"{path}: role metadata differs from Codex")
            require(body == instructions, f"{path}: role instructions differ from Codex")
            require("model" not in metadata, f"{path}: must inherit the model")
            if client == "antigravity":
                require(metadata.get("subagent") is True and metadata.get("mainAgent") is False,
                        f"{path}: expected workspace subagent")
            tools = metadata.get("tools")
            if client == "claude":
                require(isinstance(tools, str), f"{path}: expected comma-separated tools")
                tools = [tool.strip() for tool in tools.split(",")]
            require(isinstance(tools, list) and tools and all(isinstance(tool, str) for tool in tools),
                    f"{path}: expected tool list")
            if name in READ_ONLY_ROLES:
                allowed = {"name", "description", "tools"}
                if client == "antigravity":
                    allowed.update(("subagent", "mainAgent", "excludeDefaultComponents"))
                    require(metadata.get("excludeDefaultComponents") is True,
                            f"{path}: must exclude default components")
                if client == "claude":
                    allowed.add("hooks")
                    require(metadata.get("hooks") == COMMAND_GUARD, f"{path}: Bash requires the command guard")
                check_names(f"{path}: read-only metadata", set(metadata), allowed)
                check_names(f"{path}: read-only tools", set(tools), READ_ONLY_TOOLS[client])


# A prefix migration can leave earlier releases with different role names and links.
# Match the command suffix, heading and a characteristic line shared across releases.
GENERATED_SKILLS = {
    "-explain": ("# Explain ", "Use only connections supported by the evidence."),
    "-tdd": ("# Test-driven development in ", "The primary agent records the base commit, observable acceptance criteria"),
    "-deliver-feature": ("# Deliver a ", "Identify the outcome, entry point and [owner](../../../AGENTS.md#repository-map)"),
    "-orchestrate": ("# Coordinate ", "For planning, review or testing alone, stay read-only and return the requested plan"),
    "-review-change": ("# Review a ", "Use a separate [read-only assignment](../../../docs/agents/workflow.md"),
}


def skill_block_name(indicator, lines):
    """Keep indented scalar content, including hashes. A dedented comment ends the block."""
    indent = next((int(char) for char in indicator if char.isdigit()), None)
    parts = []
    for line in lines:
        if not line.strip():
            continue
        depth = len(line) - len(line.lstrip(" "))
        if indent is None:
            indent = max(1, depth)
        if depth < indent:
            break
        parts.append(line[indent:])
    # A managed command must be a single word, regardless of block folding or chomping.
    return " ".join(parts).strip()


def local_skill_names(header, path):
    """Read top-level name scalars without imposing the generated JSON format on local skills."""
    unsupported = f"{path}: unsupported skill name, use a simple name such as team-review"
    # Comments can start to the left of the mapping. Only its first key sets the root indentation.
    first = re.search(r"^ *(?=[^\s#])", header, re.M)
    if not first:
        return
    prefix = first[0]
    lines = [line.removeprefix(prefix) if line.startswith(prefix) else line.lstrip()
             for line in header.splitlines()]
    for index, line in enumerate(lines):
        match = re.fullmatch(r"""(?:name|'name'|"name")\s*:(.*)""", line)
        if not match:
            continue
        value = match[1].strip()
        scalar_line = index
        if not value or value.startswith("#"):
            for scalar_line in range(index + 1, len(lines)):
                continuation = lines[scalar_line]
                if not continuation.strip() or continuation.lstrip().startswith("#"):
                    continue
                if continuation[0].isspace():
                    value = continuation.strip()
                break
        value = re.split(r"\s+#", value, maxsplit=1)[0]
        if re.fullmatch(r"[>|](?:[+-]?[1-9]?|[1-9][+-])", value):
            name = skill_block_name(value, lines[scalar_line + 1:])
            require(name, unsupported)
            yield name
            continue
        if len(value) >= 2 and value[0] == value[-1] and value[0] in ("'", '"'):
            quote, value = value[0], value[1:-1]
            if quote == '"':
                # YAML accepts 2-, 4- and 8-digit hex escapes. Reject all remaining escapes.
                try:
                    value = re.sub(r"\\(?:x[\da-fA-F]{2}|u[\da-fA-F]{4}|U[\da-fA-F]{8})",
                                   lambda m: chr(int(m[0][2:], 16)), value)
                except (ValueError, OverflowError):
                    raise ValueError(unsupported) from None
        require(re.fullmatch(r"[\w.-]+", value), unsupported)
        yield value


def check_local_skill(path):
    """Local skills may use other frontmatter conventions. Reserve managed identities."""
    text = path.read_text(encoding="utf-8-sig")
    header, _, body = text[4:].partition("\n---\n") if text.startswith("---\n") else ("", "", text)
    require(not body.lstrip().startswith("<!-- managed-workflow -->"), f"{path}: stale managed skill")
    for candidate in {path.parent.name, *local_skill_names(header, path)}:
        require(candidate.casefold() not in RETIRED_SKILLS, f"{path}: retired managed skill {candidate}")
        require(candidate.casefold() not in SKILLS, f"{path}: duplicate managed skill {candidate}")
        for suffix, (title, phrase) in GENERATED_SKILLS.items():
            if candidate.casefold().endswith(suffix) and body.lstrip().startswith(title) and phrase in body:
                raise ValueError(f"{path}: stale managed skill {candidate}")


def check_test_first_cycle(path, body):
    """Require ordered instructions for all three stages outside fenced examples."""
    sections = re.split(r"^## (.+)$", body, flags=re.MULTILINE)
    stages = {
        "Red": ("test", "fail", "before changing production code"),
        "Green": ("same test", "pass"),
        "Refactor": ("rerun",),
    }
    seen = []
    for heading, content in zip(sections[1::2], sections[2::2], strict=True):
        if heading in stages:
            seen.append(heading)
            require(all(word in content.casefold() for word in stages[heading]),
                    f"{path}: incomplete test-first instructions for {heading}")
    require(seen == list(stages), f"{path}: expected test-first stages Red, Green and Refactor in order")


def check_skills():
    for directory in SKILL_DIRS:
        managed = set()
        for path in (ROOT / directory).glob("*/SKILL.md"):
            if path.parent.name in SKILLS:
                managed.add(path.parent.name)
            else:
                check_local_skill(path)
        check_names(directory, managed, SKILLS)
    guide = markdown_without_examples(ROOT / "AGENTS.md")
    shared, end, _ = guide.partition("<!-- shared-agents:start -->")[2].partition("<!-- shared-agents:end -->")
    require(end and "Never publish while required review is pending." in shared,
            "AGENTS.md: shared instructions must block publication during pending review")
    links = LINK.findall(shared)
    for label, name in SKILL_LINKS.items():
        target = f".agents/skills/{name}/SKILL.md"
        require((label, target) in links, f"AGENTS.md: expected [{label}]({target})")
        shared = ROOT / target
        metadata, body = read_frontmatter(shared)
        body = FENCED_BLOCK.sub("", body).strip()
        require(metadata["name"] == name and body, f"{shared}: invalid shared skill")
        if label == "implement":
            check_test_first_cycle(shared, body)
        if label == "orchestrate":
            for role in sorted(ROLES):
                require(f"`{role}`" in body, f"{shared}: missing role {role}")
        claude = ROOT / ".claude/skills" / name / "SKILL.md"
        require(claude.read_text(encoding="utf-8") == shared.read_text(encoding="utf-8"),
                f"{claude}: differs from {target}")


def project_profile():
    return tomllib.loads((ROOT / "docs/agents/project.toml").read_text(encoding="utf-8"))


LOCAL_FILES = {".codex/auth.json", ".codex/config.local.toml", ".claude/settings.local.json",
               ".gemini/settings.local.json"}
PROBES = LOCAL_FILES | {prefix + name for prefix in ("", "nested/") for name in (
    ".env", ".env.production", "private.pem", "private.key", "secrets/example.txt", "CLAUDE.local.md")}


def sensitive_path(path):
    *parents, name = path.casefold().split("/")
    return (path.casefold() in LOCAL_FILES or "secrets" in parents or name in (".env", "claude.local.md")
            or name.endswith((".pem", ".key"))
            or (name.startswith(".env.") and path.rsplit("/", 1)[-1] != ".env.example"))


def check_git_protection():
    """Inspect names in the index separately from the project's ignore policy."""
    profile = project_profile()
    exceptions = profile.get("git_exceptions", [])
    require(isinstance(exceptions, list) and all(
        isinstance(path, str) and re.fullmatch(r"[\w./ -]+", path)
        and not {"", ".", ".."}.intersection(path.split("/")) for path in exceptions),
        "git_exceptions must contain exact repository-relative filenames")
    require(profile.get("git_protection", True) is True, "git_protection must be true when specified")
    require((ROOT / ".git").exists(), "Git exclusions require a Git checkout")
    git = ["git", "--no-optional-locks", "-C", str(ROOT)]
    index = subprocess.run([*git, "ls-files", "-z", "--cached"], capture_output=True, check=True).stdout
    tracked = {name for name in index.decode("utf-8", "surrogateescape").split("\0")
               if sensitive_path(name) and name not in exceptions}
    require(not tracked, "sensitive files tracked by Git, review manually: " +
            ", ".join(json.dumps(name) for name in sorted(tracked)))

    # Verbose output identifies the matching rule. Personal excludes and negations don't count.
    missing = PROBES.difference(exceptions)
    result = subprocess.run([*git, "-c", "core.excludesFile=", "check-ignore", "--no-index",
                             "--verbose", "--stdin", "-z"], capture_output=True,
                            input=b"".join(name.encode() + b"\0" for name in sorted(missing)))
    require(result.returncode in (0, 1), "could not check Git exclusions")
    fields = iter(result.stdout.decode("utf-8", "surrogateescape").split("\0")[:-1])
    for source, _, pattern, name in zip(fields, fields, fields, fields, strict=True):
        if Path(source).name == ".gitignore" and not pattern.startswith("!"):
            missing.discard(name)
    if not missing:
        return
    message = "missing Git exclusions for " + ", ".join(sorted(missing))
    lock = ROOT / "docs/agents/template.lock.toml"
    if "git_protection" not in profile and lock.is_file():
        if tomllib.loads(lock.read_text(encoding="utf-8")).get("version") == "2.0.0":
            print(f"Warning: {message}. Required after release 2.0.0.", file=sys.stderr)
            return
    raise ValueError(message)


def check_config():
    project = project_profile()
    text = (ROOT / "AGENTS.md").read_text(encoding="utf-8")
    words = len(text.split())
    if words > 400:
        print(f"Warning: AGENTS.md has {words} words. Aim for 250-400 and keep essential safeguards.",
              file=sys.stderr)
    guide = FENCED_BLOCK.sub("", text)
    anchors = {heading.strip().lower().replace(" ", "-") for heading in re.findall(r"^## (.+)$", guide, re.M)}
    for key in ("checks", "git"):
        require(project[key] in anchors, f"AGENTS.md: missing project anchor {project[key]}")
    local = markdown_without_examples(ROOT / "docs/agents/project.md")
    for name in sorted(ROLES):
        require(f"## {name}" in local.splitlines(), f"project.md: missing instructions for {name}")

    config = tomllib.loads((ROOT / ".codex/config.toml").read_text(encoding="utf-8"))
    require(config == {"agents": {"max_concurrent_threads_per_session": 3}},
            "Codex settings differ from documented inherited settings and thread cap")
    manifest = json.loads((ROOT / PLUGIN / "plugin.json").read_text(encoding="utf-8"))
    require(manifest.get("name") == PLUGIN.name and manifest.get("version")
            and manifest.get("description"), "Invalid Antigravity manifest")
    settings = json.loads((ROOT / ".claude/settings.json").read_text(encoding="utf-8"))
    require(not settings.get("disableAllHooks"),
            "Claude settings: disableAllHooks would remove the command guard from read-only roles")
    permissions = settings["permissions"]
    allow = permissions["allow"]
    require(isinstance(allow, list) and all(isinstance(rule, str) for rule in allow),
            "Invalid Claude allow rules")
    deny = permissions["deny"]
    require(isinstance(deny, list) and all(isinstance(rule, str) for rule in deny),
            "Invalid Claude deny rules")
    required = project["required_read_denials"]
    require(isinstance(required, list) and required and all(rule in deny for rule in required),
            "Claude settings must deny the project's secret file patterns")
    require("@AGENTS.md" in (ROOT / "CLAUDE.md").read_text(encoding="utf-8").splitlines(),
            "CLAUDE.md: missing shared instructions import")


def markdown_without_examples(document):
    return FENCED_BLOCK.sub("", document.read_text(encoding="utf-8"))


def untracked_notes():
    """Personal notes are not part of the setup. Staging one includes it in the checks."""
    if not (ROOT / ".git").exists():
        return set()
    listing = subprocess.run(["git", "-C", str(ROOT), "ls-files", "-z", "--others", "--", ":(glob)*.md", "docs"],
                             check=True, capture_output=True).stdout.decode("utf-8")
    return {ROOT / name for name in listing.split("\0") if name.endswith(".md")}


def check_links(skipped=None):
    if skipped is None:
        skipped = untracked_notes()
    local_paths = [ROOT / path for path in project_profile()["local_paths"]]
    documents = [path for path in ROOT.glob("*.md") if path not in local_paths]
    documents.extend(path for path in (ROOT / "docs").rglob("*.md")
                     if not any(path.is_relative_to(local) for local in local_paths))
    documents = [path for path in documents if path not in skipped]
    for directory in AGENT_DOC_DIRS:
        documents.extend((ROOT / directory).rglob("*.md"))
    for document in documents:
        # Fenced examples can contain placeholder links.
        text = markdown_without_examples(document)
        for target in link_targets(text):
            url = urlsplit(target)
            if url.scheme or url.netloc or not url.path:
                continue
            destination = (document.parent / unquote(url.path)).resolve()
            require(destination.is_relative_to(ROOT), f"{document}: link leaves checkout: {target}")
            require(destination.exists(), f"{document}: missing link target: {target}")
    return len(documents)


def repo_path_exists(base, path):
    # Check each component with case-sensitive matching on Windows too.
    path = Path(normpath(base / path))
    if not path.is_relative_to(ROOT):
        return False
    matches = [ROOT]
    for part in path.relative_to(ROOT).parts:
        matches = [child for directory in matches if directory.is_dir()
                   for child in directory.iterdir() if fnmatchcase(child.name, part)]
    return bool(matches)


def check_instruction_paths(skipped=None):
    if skipped is None:
        skipped = untracked_notes()
    local_paths = project_profile()["local_paths"]
    documents = [ROOT / name for name in ("AGENTS.md", "CLAUDE.md", "GEMINI.md",
                                           "docs/agents/workflow.md", "docs/agents/project.md")]
    documents.extend(path for path in (ROOT / "docs").glob("*-setup.md") if path not in skipped)
    documents.extend(ROOT / codex_path(name) for name in sorted(ROLES))
    for directory in AGENT_DOC_DIRS:
        documents.extend((ROOT / directory).rglob("*.md"))

    for document in documents:
        text = markdown_without_examples(document)
        # Links have their own check. A code span in prose names a path only
        # when it looks like a source filename or a relative directory path.
        text = re.sub(r"\[[^\]]+\]\([^)]+\)", "", text)
        for value in re.findall(r"`([^`\r\n]+)`", text):
            path = value.removeprefix("@")
            directory_path = re.fullmatch(r"[\w.*?/-]+/", path)
            glob_path = "/" in path and re.fullmatch(r"[\w./-]+/\w+[.*?]+", path)
            if path in local_paths or path.startswith("/") or not (
                    SOURCE_NAME.fullmatch(path) or directory_path or glob_path):
                continue
            if value.startswith("@"):
                exists = repo_path_exists(ROOT, path)
            elif path.startswith(("./", "../")):
                exists = repo_path_exists(document.parent, path)
            else:
                exists = repo_path_exists(ROOT, path) or repo_path_exists(document.parent, path)
            require(exists, f"{document.relative_to(ROOT)}: missing instruction path: {value}")


def main():
    try:
        check_git_protection()
        check_config()
        check_roles()
        check_skills()
        skipped = untracked_notes()
        documents = check_links(skipped)
        check_instruction_paths(skipped)
    except (ValueError, KeyError, OSError, subprocess.CalledProcessError) as error:
        print(f"Agent setup check failed: {error}", file=sys.stderr)
        return 1
    print(f"Agent setup OK: {len(ROLES)} roles across {len(CLIENTS) + 1} formats, "
          f"{len(SKILLS)} shared skills, {documents} Markdown files.")
    if skipped:
        names = ", ".join(sorted(path.relative_to(ROOT).as_posix() for path in skipped))
        print(f"Skipped untracked notes: {names}. Stage a note to check its links.")
    print("Client runtime discovery is a separate check; see docs/*-setup.md.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
