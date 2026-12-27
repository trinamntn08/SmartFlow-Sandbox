"""Verify the installed agent release and its generated files offline."""

import hashlib
import json
from pathlib import Path
import re
import sys
import tomllib

sys.dont_write_bytecode = True
import generate


ROOT = Path(__file__).resolve().parents[2]
SOURCE = "trinamntn08/agents-config-template"
LOCK = "docs/agents/template.lock.toml"
CONFIG = "tools/agent_config"
VERSION = f"{CONFIG}/VERSION"

# Only these files and the generator's explicit shared scripts leave the template.
# sync.py and its tests are private. Never export entire directories.
EXTRA = {
    f"{CONFIG}/{name}" for name in (
        "README.md", "VERSION", "generate.py", "verify.py", "roles.md", "roles.toml")
} | {f"{CONFIG}/files/{name}.in" for name in generate.SHARED_FILES} | {
    f"{CONFIG}/skills/{name}" for name in generate.SKILLS
} | {"tools/test_generate_agents.py", "tools/agent_usage.py",
     "tools/test_agent_usage.py", "tools/test_codex_usage.py"}
SNAPSHOT = EXTRA | {f"tools/{name}" for name in generate.SHARED_SCRIPTS}


def snapshot():
    files = {}
    for name in sorted(SNAPSHOT):
        path = ROOT / name
        if path.resolve() != path:
            raise ValueError(f"Refusing redirected snapshot file: {path}")
        files[name] = path.read_bytes().decode("utf-8").replace("\r\n", "\n")
    return files


def release(files, commit):
    version = files[VERSION].strip()
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version):
        raise ValueError(f"Invalid release version in {VERSION}")
    if not isinstance(commit, str) or not re.fullmatch(r"[a-f0-9]{40}", commit):
        raise ValueError(f"Expected a full template commit in {LOCK}")
    metadata = dict(source=SOURCE, version=version, commit=commit)
    data = json.dumps([metadata, files], sort_keys=True, separators=(",", ":"))
    return dict(metadata, sha256=hashlib.sha256(data.encode("utf-8")).hexdigest())


def main():
    try:
        path = ROOT / LOCK
        if path.resolve() != path:
            raise ValueError(f"Refusing redirected lock: {path}")
        lock = tomllib.loads(path.read_text(encoding="utf-8"))
        if release(snapshot(), lock.get("commit")) != lock:
            raise ValueError(f"Shared tooling differs from {LOCK}. Restore or resync the release.")
        drift = [str(path) for path, _ in generate.differences(ROOT)]
        if drift:
            raise ValueError("Stale generated files:\n" + "\n".join(drift))
    except (OSError, ValueError, KeyError) as error:
        print(f"Agent release verification failed: {error}", file=sys.stderr)
        return 1
    print(f"Agent release {lock['version']} ({lock['commit']}) verified.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
