"""Check the project agent setup with Python 3.11+. Generated from SmartFlow-Sandbox/tools/agent_config."""

from fnmatch import fnmatchcase
import json
from os.path import normpath
from pathlib import Path
import re
import sys
from urllib.parse import unquote, urlsplit

if sys.version_info < (3, 11):
    raise SystemExit("Agent setup checks require Python 3.11+.")

import tomllib


ROOT = Path(__file__).resolve().parents[1]
READ_ONLY_ROLES = {"graph-tester", "workspace-tester", "change-reviewer"}
ROLES = {"ui-builder", "domain-builder", "tdd-engineer"} | READ_ONLY_ROLES
TDD_SKILL = "smartflow-sandbox-tdd"
SKILL_LINKS = {
    "orchestration": "smartflow-sandbox-orchestrate",
    "delivery": "smartflow-sandbox-deliver-feature",
    "TDD": TDD_SKILL,
    "review": "smartflow-sandbox-review-change",
}
SKILLS = set(SKILL_LINKS.values())
PLUGIN = Path(".agents/plugins/smartflow-sandbox")
CLIENTS = {
    "antigravity": PLUGIN / "agents",
    "gemini": Path(".gemini/agents"),
    "claude": Path(".claude/agents"),
}
AGENT_DOC_DIRS = (*CLIENTS.values(), Path(".agents/skills"), Path(".claude/skills"))
# Keep this policy independent of the renderer so a broadened tool list fails CI.
READ_ONLY_TOOLS = {
    "antigravity": {"read_file", "send_message"},
    "gemini": {"read_file", "list_directory", "glob", "grep_search"},
    "claude": {"Read", "Glob", "Grep"},
}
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


def check_role_links(guide, name):
    # A link to another existing role passes the ordinary file check.
    rows = [line for line in guide.splitlines() if re.match(rf"^\|\s*`{name}`\s*\|", line)]
    targets = [codex_path(name).as_posix()]
    targets.extend(f"{directory.as_posix()}/{name}.md" for directory in CLIENTS.values())
    require(len(rows) == 1 and link_targets(rows[0]) == targets,
            f"AGENTS.md: expected one {name} row with matching links for all clients")


def role_names(directory, suffix):
    return {path.relative_to(directory).with_suffix("").as_posix()
            for path in directory.rglob("*" + suffix)}


def is_restricted_plugin_role(path):
    """Recognize previous role files even after a plugin or file rename."""
    if path.stem.casefold() in READ_ONLY_ROLES:
        return True
    text = path.read_text(encoding="utf-8-sig", errors="replace")
    if not text.startswith("---\n"):
        return False
    header = text[4:].partition("\n---\n")[0]
    names = re.findall(r"""^name[ \t]*:[ \t]*['"]?([\w-]+)['"]?[ \t]*(?:#.*)?$""", header, re.M)
    return any(name.casefold() in READ_ONLY_ROLES for name in names)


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
    guide = markdown_without_examples(ROOT / "AGENTS.md")
    for name in sorted(ROLES):
        check_role_links(guide, name)
        path = ROOT / codex_path(name)
        source = tomllib.loads(path.read_text(encoding="utf-8"))
        require(set(source) == {"name", "description", "developer_instructions"},
                f"{path}: expected only name, description and developer_instructions")
        require(source["name"] == name, f"{path}: role name must match filename")
        for field in ("description", "developer_instructions"):
            require(isinstance(source[field], str) and source[field].strip(), f"{path}: invalid {field}")
        instructions = source["developer_instructions"].strip()
        require(f".agents/skills/{TDD_SKILL}/SKILL.md" in instructions,
                f"{name}: missing shared TDD instructions")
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
            if client == "gemini":
                require(metadata.get("kind") == "local", f"{path}: expected local agent")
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
                if client == "gemini":
                    allowed.add("kind")
                check_names(f"{path}: read-only metadata", set(metadata), allowed)
                check_names(f"{path}: read-only tools", set(tools), READ_ONLY_TOOLS[client])


def check_skills():
    for directory in (".agents/skills", ".claude/skills"):
        names = {path.parent.name for path in (ROOT / directory).glob("*/SKILL.md")}
        check_names(directory, names, SKILLS)
    links = LINK.findall(markdown_without_examples(ROOT / "AGENTS.md"))
    for label, name in SKILL_LINKS.items():
        target = f".agents/skills/{name}/SKILL.md"
        require((label, target) in links, f"AGENTS.md: expected [{label}]({target})")
        shared = ROOT / target
        metadata, body = read_frontmatter(shared)
        body = FENCED_BLOCK.sub("", body).strip()
        require(metadata["name"] == name and body, f"{shared}: invalid shared skill")
        if name != TDD_SKILL:
            require(f"../{TDD_SKILL}/SKILL.md" in link_targets(body),
                    f"{shared}: missing shared TDD link")
        if label == "orchestration":
            for role in sorted(ROLES):
                require(f"`{role}`" in body, f"{shared}: missing role {role}")
        wrapper = ROOT / ".claude/skills" / name / "SKILL.md"
        wrapper_metadata, wrapper_body = read_frontmatter(wrapper)
        wrapper_body = FENCED_BLOCK.sub("", wrapper_body)
        require(wrapper_metadata == metadata, f"{wrapper}: metadata differs from shared skill")
        require(f"../../../{target}" in link_targets(wrapper_body),
                f"{wrapper}: missing shared workflow reference")


def project_profile():
    return tomllib.loads((ROOT / "docs/agents/project.toml").read_text(encoding="utf-8"))


def check_config():
    project = project_profile()
    require(project["slug"] == PLUGIN.name and project["project"] == "SmartFlow Sandbox",
            "Project profile changed. Regenerate the shared agent files.")
    guide = markdown_without_examples(ROOT / "AGENTS.md")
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
    for filename, directive in (("CLAUDE.md", "@AGENTS.md"), ("GEMINI.md", "@./AGENTS.md")):
        require(directive in (ROOT / filename).read_text(encoding="utf-8").splitlines(),
                f"{filename}: missing shared instructions import")


def markdown_without_examples(document):
    return FENCED_BLOCK.sub("", document.read_text(encoding="utf-8"))


def check_links():
    local_paths = [ROOT / path for path in project_profile()["local_paths"]]
    documents = [path for path in ROOT.glob("*.md") if path not in local_paths]
    documents.extend(path for path in (ROOT / "docs").rglob("*.md")
                     if not any(path.is_relative_to(local) for local in local_paths))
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


def check_instruction_paths():
    local_paths = project_profile()["local_paths"]
    documents = [ROOT / name for name in ("AGENTS.md", "CLAUDE.md", "GEMINI.md",
                                           "docs/agents/workflow.md", "docs/agents/project.md")]
    documents.extend((ROOT / "docs").glob("*-setup.md"))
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
        check_config()
        check_roles()
        check_skills()
        documents = check_links()
        check_instruction_paths()
    except (ValueError, KeyError, OSError) as error:
        print(f"Agent setup check failed: {error}", file=sys.stderr)
        return 1
    print(f"Agent setup OK: {len(ROLES)} roles across {len(CLIENTS) + 1} formats, "
          f"{len(SKILLS)} shared skills and wrappers, {documents} Markdown files.")
    print("Client runtime discovery is a separate check; see docs/*-setup.md.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
