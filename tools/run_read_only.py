"""Run a project tester or reviewer in a separate read-only Codex session."""

import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time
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


def codex_command(model=None, usage=False):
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
    if usage:
        command.append("--json")
    return command + ["--web-search", "disabled", "-"]


def token_summary(usage):
    if isinstance(usage, dict):
        total, cached, output = (usage.get(key) for key in ("input_tokens", "cached_input_tokens", "output_tokens"))
        if all(type(n) is int and n >= 0 for n in (total, cached, output)) and cached <= total:
            return f"{total - cached} new input, {cached} cached input, {output} output tokens"
    return "tokens unavailable"


def emit_answer(role, answer):
    if not isinstance(answer, str) or not answer.strip():
        print(f"{role}: incomplete assignment, no final answer received.", file=sys.stderr)
        return 1
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(errors="replace")
    print(answer, end="" if answer.endswith("\n") else "\n")
    return 0


def run_with_usage(command, role, prompt):
    # One ephemeral exec runs one turn. Keep the final reply and counts, never replay the event stream.
    start = time.monotonic()
    result = subprocess.run(command, cwd=ROOT, input=prompt, stdout=subprocess.PIPE)
    elapsed = time.monotonic() - start
    answer = error = usage = None
    completed = False
    for line in result.stdout.splitlines():
        try:
            event = json.loads(line)
        except ValueError:
            # A damaged final message must not promote a progress update to a review.
            answer = None
            continue
        match event:
            case {"type": "item.completed", "item": {"type": "agent_message"} as item}:
                completed = False
                answer = None if item.get("phase") == "commentary" else item.get("text")
            case {"type": "turn.completed"}:
                completed = True
                usage = event.get("usage")
            case {"type": "turn.failed"}:
                completed = False
                if isinstance(event.get("error"), dict):
                    error = event["error"].get("message")
            case {"type": "error", "message": str(message)}:
                error = message
    if result.returncode and isinstance(error, str) and error:
        print(error, file=sys.stderr)
    print(f"{role}: {elapsed:.1f}s elapsed, {token_summary(usage)}", file=sys.stderr)
    return result.returncode or emit_answer(role, answer if completed else None)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument("role", choices=sorted(READ_ONLY_ROLES))
    parser.add_argument("brief", nargs="?", help="Assignment text (defaults to piped UTF-8 input)")
    parser.add_argument("--usage", action="store_true", help="Report elapsed time and token counts on stderr")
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
        prompt = f"Role: {args.role}\n{role_instructions(args.role)}\n\nAssignment:\n{brief}\n".encode("utf-8")
        command = codex_command(args.model, args.usage)
        if args.usage:
            return run_with_usage(command, args.role, prompt)
        result = subprocess.run(command, cwd=ROOT, input=prompt, stdout=subprocess.PIPE)
        return result.returncode or emit_answer(args.role, result.stdout.decode("utf-8", errors="replace"))
    except (OSError, ValueError, KeyError) as error:
        print(f"Read-only launch failed: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
