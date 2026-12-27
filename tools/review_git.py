"""Limit a read-only Claude role to Git inspection. Its PreToolUse hook sends each Bash call here as JSON.

Exit code 0 leaves the call to the session's own permissions. Exit code 2 blocks it and shows Claude the reason.
Allowed commands can still refresh Git's index and run converters or signature checks set up in the local Git
configuration, such as the PDF text converter in Git for Windows.
"""

import json
import re
import shlex
import sys


# Short options by subcommand. Those that name another file, such as blame -S or diff -O, are left out because Git
# can print what it reads there.
HISTORY = r"-(\d+|n\d*|U\d+|[MC]\d*%?|[SGL].*|[bcimprstuwzEFR]+)"
SHORT_OPTIONS = {
    "blame": r"-(L.*|[MC]\d*|[befklnpstw]+)",
    "diff": HISTORY,
    "log": HISTORY,
    "ls-files": r"-[cdkmostuvz]+",
    "merge-base": r"-a",
    "rev-list": r"-(\d+|n\d*)",
    "rev-parse": r"-q",
    "show": HISTORY,
    "status": r"-([bsvz]+|u(no|normal|all)?)",
}
# Anything else could start another command, expand to a hidden option or redirect output.
PLAIN_TEXT = re.compile(r"""[A-Za-z0-9 _./:@^~,=+%"'-]+""")
# On Windows C:../x and D:x also leave the checkout. Git then compares them as ordinary files.
OUTSIDE_CHECKOUT = re.compile(r"[~/]|[A-Za-z]:|(.*/)?\.\.(/|$)")
# List what is allowed. Git accepts abbreviations, so refusing --output alone would miss --outpu.
LONG_OPTIONS = {
    "--abbrev-commit", "--abbrev-ref", "--all", "--ancestry-path", "--author", "--branch", "--cached", "--check",
    "--count", "--date", "--decorate", "--deleted", "--diff-filter", "--exclude-standard", "--exit-code",
    "--find-renames", "--first-parent", "--follow", "--format", "--function-context", "--graph", "--grep",
    "--ignore-all-space", "--ignore-blank-lines", "--ignore-space-change", "--is-ancestor", "--left-right",
    "--line-porcelain", "--max-count", "--merge-base", "--merges", "--modified", "--name-only", "--name-status",
    "--no-color", "--no-ext-diff", "--no-merges", "--no-patch", "--no-renames", "--no-textconv", "--numstat",
    "--oneline", "--others", "--patch", "--porcelain", "--pretty", "--quiet", "--raw", "--reverse", "--short",
    "--shortstat", "--show-toplevel", "--since", "--staged", "--stat", "--summary", "--text", "--unified",
    "--until", "--untracked-files", "--verify", "--word-diff",
}


def refusal(command):
    """Return why a command is refused, or None when it only inspects this checkout."""
    if not PLAIN_TEXT.fullmatch(command):
        return "shell syntax is not allowed"
    try:
        words = shlex.split(command)
    except ValueError as error:
        return str(error)
    if words[:2] == ["git", "--no-pager"]:
        del words[1]
    if len(words) < 2 or words[0] != "git" or words[1] not in SHORT_OPTIONS:
        return "expected git followed by one of " + ", ".join(SHORT_OPTIONS)
    for word in words[2:]:
        if word.startswith("--"):
            allowed = word == "--" or word.partition("=")[0] in LONG_OPTIONS
        else:
            allowed = not word.startswith("-") or re.fullmatch(SHORT_OPTIONS[words[1]], word)
        if not allowed:
            return f"option {word} is not on the allowed list"
        if OUTSIDE_CHECKOUT.match(word):
            return f"{word} is outside this checkout"
    return None


def main():
    try:
        reason = refusal(json.loads(sys.stdin.buffer.read())["tool_input"]["command"])
    except (ValueError, KeyError, TypeError) as error:
        reason = f"unreadable hook input ({error})"
    if reason is None:
        return 0
    print(f"Blocked: this role is read-only and {reason}. Run one plain Git inspection command. Use Read, Glob "
          "and Grep for files. Ask the primary agent for anything else.", file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main())
