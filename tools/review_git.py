"""Limit a read-only Claude role to Git inspection. Its PreToolUse hook sends each Bash call here as JSON.

Exit code 0 leaves the call to the session's own permissions. Exit code 2 blocks it and shows Claude the reason.
Allowed commands can still refresh Git's index and run converters or signature checks set up in the local Git
configuration, such as the PDF text converter in Git for Windows.

Arguments that name a path denied by a Read rule in the project's Claude settings are refused too. This cannot
hide content from a command that never names the path. A diff of a whole commit shows every file it changed, and
a blob can be shown by its id. Keep secrets out of history.
"""

from fnmatch import fnmatchcase
import json
from pathlib import Path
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
SEPARATOR = re.compile(r"[:=]|\.{2,}")
# Each separator in one part of a path adds names to compare. Ordinary arguments have a few.
MOST_SEPARATORS = 12


def absolute_parts(path):
    """Claude spells Windows drive C: as /c in absolute rules."""
    return path.as_posix().replace(":", "").strip("/").casefold().split("/")


def project_patterns(pattern, root):
    """Remove the checkout prefix before matching Git's repository-relative paths."""
    if pattern.startswith("~/"):
        pattern = "//" + "/".join(absolute_parts(Path.home())) + pattern[1:]
    if not pattern.startswith("//"):
        return [pattern]
    parts = [part for part in pattern.casefold().split("/") if part not in ("", ".")]
    # A ** can consume any number of checkout components. Keep all possible suffixes.
    positions = {0}
    for folder in absolute_parts(root):
        following = set()
        for i in positions:
            while i < len(parts) and parts[i] == "**":
                following.add(i)
                i += 1
            if i == len(parts):
                raise ValueError("settings deny all reads in this checkout")
            if fnmatchcase(folder, parts[i]):
                following.add(i + 1)
        positions = following
    if any(all(part == "**" for part in parts[i:]) for i in positions):
        raise ValueError("settings deny all reads in this checkout")
    return ["/".join(parts[i:]) for i in positions]


def protected_patterns(*settings):
    """Paths that Read rules deny to the file tools. Git must not print them from a commit or the index."""
    patterns = []
    for path in settings:
        if path.is_file():
            rules = json.loads(path.read_text(encoding="utf-8")).get("permissions", {}).get("deny", [])
            # Rules in another shape would protect nothing. Stop instead.
            if not isinstance(rules, list) or not all(isinstance(rule, str) for rule in rules):
                raise ValueError(f"{path.name}: expected a list of rules in permissions.deny")
            # A blanket denial also covers commands without path arguments.
            if any(rule.strip() in {"Read", "Read()", "Read(*)"} for rule in rules):
                raise ValueError(f"{path.name}: settings deny all reads")
            for rule in rules:
                rule = rule.strip()
                if rule.startswith("Read(") and rule.endswith(")"):
                    patterns.extend(project_patterns(rule[5:-1], path.parent.parent))
    return patterns


def names(part):
    """Return what one part of an argument can name, or None when it has too many separators to compare.

    A revision, line range or option can precede a path and a revision range can follow it. A name can hold these
    characters too, so offer every stretch between two of them.
    """
    cuts = [match.span() for match in SEPARATOR.finditer(part)]
    if len(cuts) > MOST_SEPARATORS:
        return None
    starts, ends = [0, *(end for _, end in cuts)], [*(start for start, _ in cuts), len(part)]
    return {part[start:end] for start in starts for end in ends} - {"", "."}


def covers(pattern, found):
    """Whether a rule matches the names from some position. Everything below a protected folder is protected."""
    # after[index] tells whether the rule from that component on matches the names that follow.
    after = [True] * (len(pattern) + 1)
    for index in reversed(range(len(pattern))):
        after[index] = pattern[index] == "**" and after[index + 1]
    for candidates in reversed(found):
        here = [True] * (len(pattern) + 1)
        for index in reversed(range(len(pattern))):
            if pattern[index] == "**":
                here[index] = here[index + 1] or after[index]
            else:
                here[index] = after[index + 1] and any(fnmatchcase(name, pattern[index]) for name in candidates)
        if here[0]:
            return True
        after = here
    return False


def protection(word, patterns):
    """Return why the Read rules refuse an argument.

    Compare at any depth, in any letter case and with each part cut at any separator. A refusal can therefore be
    wrong, but a protected path cannot pass. The work grows in step with the length of the argument.
    """
    found = [names(part) for part in word.casefold().split("/")]
    if None in found:
        return "an argument has too many of : = .. in one part to compare with the project's Read rules"
    found = [candidates for candidates in found if candidates]
    for pattern in patterns:
        wanted = [part for part in pattern.casefold().split("/") if part not in ("", ".")]
        if wanted and covers(wanted, found):
            return f"the project's Read rules protect {word}"
    return None


def refusal(command, protected=()):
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
        reason = protection(word, protected) if protected else None
        if reason:
            return reason
    return None


def main():
    try:
        claude = Path(__file__).resolve().parents[1] / ".claude"
        protected = protected_patterns(claude / "settings.json", claude / "settings.local.json")
        reason = refusal(json.loads(sys.stdin.buffer.read())["tool_input"]["command"], protected)
    except (ValueError, KeyError, TypeError, AttributeError, OSError) as error:
        reason = f"unreadable hook input or settings ({error})"
    if reason is None:
        return 0
    print(f"Blocked: this role is read-only and {reason}. Run one plain Git inspection command. Use Read, Glob "
          "and Grep for files. Ask the primary agent for anything else.", file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main())
