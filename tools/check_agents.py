"""Check shared agent setup with Python 3.11+; no client or extra packages needed."""

import json
from pathlib import Path
import re
import sys
from urllib.parse import unquote, urlsplit

if sys.version_info < (3, 11):
    raise SystemExit("Agent setup checks require Python 3.11+ (the app still supports 3.9+).")

import tomllib


ROOT = Path(__file__).resolve().parents[1]
ROLES = {"ui-builder", "domain-builder", "change-reviewer"}
SKILLS = {"smartflow-sandbox-deliver-feature", "smartflow-sandbox-review-change"}
PLUGIN = Path(".agents/plugins/smartflow-sandbox")
CLIENTS = {
    "antigravity": PLUGIN / "agents",
    "gemini": Path(".gemini/agents"),
    "claude": Path(".claude/agents"),
}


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


def check_roles():
    codex = ROOT / ".codex/agents"
    require({path.stem for path in codex.glob("*.toml")} == ROLES, "Codex role set differs")
    for client, directory in CLIENTS.items():
        require({path.stem for path in (ROOT / directory).glob("*.md")} == ROLES,
                f"{client}: role set differs")
    for name in sorted(ROLES):
        source = tomllib.loads((codex / f"{name}.toml").read_text(encoding="utf-8"))
        require(source["name"] == name and source["description"], f"{name}: invalid Codex metadata")
        instructions = source["developer_instructions"].strip()
        require(instructions, f"{name}: empty instructions")
        require("model" not in source and "model_reasoning_effort" not in source,
                f"{name}: Codex must inherit the model")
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
            if name == "change-reviewer":
                editing = {"Edit", "Write", "edit_file", "write_file", "replace", "*"}
                require(not editing.intersection(tools), f"{path}: reviewer has file-edit tools")


def check_skills():
    for directory in (".agents/skills", ".claude/skills"):
        require({path.parent.name for path in (ROOT / directory).glob("*/SKILL.md")} == SKILLS,
                f"{directory}: skill set differs")
    for name in sorted(SKILLS):
        shared = ROOT / ".agents/skills" / name / "SKILL.md"
        metadata, body = read_frontmatter(shared)
        require(metadata["name"] == name and body, f"{shared}: invalid shared skill")
        wrapper = ROOT / ".claude/skills" / name / "SKILL.md"
        wrapper_metadata, wrapper_body = read_frontmatter(wrapper)
        require(wrapper_metadata == metadata, f"{wrapper}: metadata differs from shared skill")
        require(f"../../../.agents/skills/{name}/SKILL.md" in wrapper_body,
                f"{wrapper}: missing shared workflow reference")


def check_config():
    config = tomllib.loads((ROOT / ".codex/config.toml").read_text(encoding="utf-8"))
    require(config == {"agents": {"max_concurrent_threads_per_session": 3}},
            "Codex settings differ from documented inherited settings and thread cap")
    manifest = json.loads((ROOT / PLUGIN / "plugin.json").read_text(encoding="utf-8"))
    require(manifest.get("name") == PLUGIN.name and manifest.get("version")
            and manifest.get("description"), "Invalid Antigravity manifest")
    settings = json.loads((ROOT / ".claude/settings.json").read_text(encoding="utf-8"))
    allow = settings["permissions"]["allow"]
    require(isinstance(allow, list) and all(isinstance(rule, str) for rule in allow),
            "Invalid Claude allow rules")
    for filename, directive in (("CLAUDE.md", "@AGENTS.md"), ("GEMINI.md", "@./AGENTS.md")):
        require(directive in (ROOT / filename).read_text(encoding="utf-8").splitlines(),
                f"{filename}: missing shared instructions import")


def check_links():
    documents = [ROOT / name for name in ("README.md", "AGENTS.md", "CLAUDE.md", "GEMINI.md")]
    for directory in ("docs", ".agents", ".claude", ".gemini"):
        documents.extend((ROOT / directory).rglob("*.md"))
    for document in documents:
        text = document.read_text(encoding="utf-8")
        # C++ lambdas in fenced examples can resemble Markdown links.
        text = re.sub(r"^ {0,3}(`{3,}|~{3,})[^\n]*\n.*?^ {0,3}\1[ \t]*$", "", text, flags=re.MULTILINE | re.DOTALL)
        for target in re.findall(r"\[[^\]]+\]\(([^)]+)\)", text):
            url = urlsplit(target)
            if url.scheme or url.netloc or not url.path:
                continue
            destination = (document.parent / unquote(url.path)).resolve()
            require(destination.is_relative_to(ROOT), f"{document}: link leaves checkout: {target}")
            require(destination.exists(), f"{document}: missing link target: {target}")
    return len(documents)


def main():
    try:
        check_config()
        check_roles()
        check_skills()
        documents = check_links()
    except (ValueError, KeyError, OSError) as error:
        print(f"Agent setup check failed: {error}", file=sys.stderr)
        return 1
    print(f"Agent setup OK: 3 roles across 4 formats, 2 shared skills and wrappers, {documents} Markdown files.")
    print("Client runtime discovery is a separate check; see docs/*-setup.md.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
