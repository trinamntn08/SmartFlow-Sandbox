"""Select the SmartFlow checks affected by the commits in a CI run."""

import argparse
import os
import subprocess

CHECKS = ("native", "portable", "installed")
SOURCE_ONLY = {
    "AGENTS.md", "CLAUDE.md", "GEMINI.md", "README.md",
    "tools/agent_usage.py", "tools/check_agents.py", "tools/render_architecture.py",
    "tools/review_git.py", "tools/run_read_only.py", "tools/task_worktree.py",
    "tools/test_agent_usage.py", "tools/test_check_agents.py", "tools/test_codex_usage.py",
    "tools/test_generate_agents.py", "tools/test_render_architecture.py",
    "tools/test_review_git.py", "tools/test_run_read_only.py", "tools/test_task_worktree.py",
}
SOURCE_ONLY_DIRECTORIES = (".agents/", ".claude/", ".codex/", "docs/", "tools/agent_config/")
PORTABLE_ONLY = {
    "tools/build_wasm.py", "tests/portable.mjs", "tests/typescript.mjs", "tests/workspace-sdk.mjs",
}
NATIVE_ONLY = ("python/", "resources/", "src/app/", "src/log/", "src/runtime/", "tests/workspace/")

# The install still runs on Windows for the desktop smoke. These paths need
# native tests but do not change the installed Python or Qt SDK contracts.
DESKTOP_OR_INTERNAL = ("resources/", "src/app/desktop/", "tests/workspace/")


def required_checks(paths):
    checks = set()
    for path in paths:
        if path in SOURCE_ONLY or path.startswith(SOURCE_ONLY_DIRECTORIES):
            continue
        if path in PORTABLE_ONLY or path.startswith("sdk/typescript/"):
            checks.add("portable")
            continue
        checks.add("native")
        if not path.startswith(NATIVE_ONLY):
            checks.add("portable")
        if not path.startswith(DESKTOP_OR_INTERNAL):
            checks.add("installed")
    return checks


def changes_since(base):
    if not base:
        return None
    try:
        # Resolving the endpoints first makes a missing shallow parent an
        # explicit full-run fallback. A rename counts as a deletion and add.
        revision = subprocess.check_output(
            ["git", "rev-parse", "--verify", "--end-of-options", base + "^{commit}"],
            stderr=subprocess.DEVNULL,
            text=True,
        ).strip()
        paths = subprocess.check_output(
            ["git", "diff", "--no-renames", "--name-status", "-z", revision, "HEAD", "--"],
            stderr=subprocess.DEVNULL,
        )
    except (OSError, subprocess.CalledProcessError):
        return None
    entries = paths.split(b"\0")[:-1]
    result = []
    for status, path in zip(entries[::2], entries[1::2], strict=True):
        # CMake requires this file at install time. Route removal or replacement
        # with a different file type through packaging even if installed docs
        # are normally source-only.
        if path == b"README.md" and status in (b"D", b"T"):
            return None
        result.append(os.fsdecode(path))
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base")
    paths = changes_since(parser.parse_args().base)
    checks = CHECKS if paths is None else required_checks(paths)
    for check in CHECKS:
        print(f"{check}={'true' if check in checks else 'false'}")


if __name__ == "__main__":
    main()
