"""Run a project tester or reviewer in a separate read-only Codex session."""

import argparse
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tomllib

from check_agents import READ_ONLY_ROLES, ROOT, check_roles, codex_path


def model_name(value):
    # Codex must not read the value as another option.
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._:/-]*", value):
        raise argparse.ArgumentTypeError("expected a model name without spaces or a leading dash")
    return value


def role_instructions(role):
    # Validate the installed copies, including the absence of writable aliases.
    check_roles()
    profile = (ROOT / codex_path(role)).read_text(encoding="utf-8")
    return tomllib.loads(profile)["developer_instructions"]


def codex_command(model=None):
    windows = sys.platform == "win32"
    found = shutil.which("codex.exe" if windows else "codex")
    executable = Path(found).resolve() if found else None
    if not executable or executable.is_relative_to(ROOT):
        raise ValueError("Install the Codex CLI on PATH outside this checkout.")
    # Set exec's own policy. A global approval option can leave exec on-request.
    command = [str(executable), "exec", "-c", 'approval_policy="never"']
    if windows:
        command.extend(["-c", "windows.sandbox=mxc"])
    command.extend(["--sandbox", "read-only", "--ephemeral",
                    "--ignore-user-config", "--ignore-rules"])
    # Host integrations can act outside the local command sandbox.
    for feature in ("multi_agent", "multi_agent_v2", "apps", "plugins", "hooks",
                    "computer_use", "skill_mcp_dependency_install"):
        command.extend(["--disable", feature])
    if model:
        command.extend(["--model", model])
    return command + ["-c", 'web_search="disabled"', "-"]


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument("role", choices=sorted(READ_ONLY_ROLES))
    parser.add_argument("brief", nargs="?", help="Assignment text (defaults to piped UTF-8 input)")
    parser.add_argument("--model", type=model_name,
                        help="Codex model for this run (config.toml is ignored, so the default is the CLI's own)")
    # Python 3.11's parse_args rejects --model between the role and the assignment.
    args = parser.parse_intermixed_args(argv)
    try:
        brief = args.brief
        if brief is None and not sys.stdin.isatty():
            brief = sys.stdin.buffer.read().decode("utf-8-sig")
        if not brief or not brief.strip():
            parser.error("Provide a nonempty assignment argument or pipe one through stdin.")
        prompt = f"Role: {args.role}\n{role_instructions(args.role)}\n\nAssignment:\n{brief}\n"
        return subprocess.run(codex_command(args.model), cwd=ROOT, input=prompt.encode("utf-8")).returncode
    except (OSError, ValueError, KeyError) as error:
        print(f"Read-only launch failed: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
