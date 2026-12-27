"""Check which commands the Claude reviewer can run. Maintained in SmartFlow-Sandbox/tools."""

import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

import check_agents
import review_git


def find_shell():
    """Claude Code runs hooks in sh, or in Git Bash on Windows. Avoid the WSL launcher of the same name."""
    if sys.platform != "win32":
        return shutil.which("sh")
    git = shutil.which("git")
    candidates = [folder / "bin/bash.exe" for folder in Path(git).resolve().parents] if git else []
    return next((str(path) for path in candidates if path.is_file()), None)


class ReviewCommands(unittest.TestCase):
    def test_inspection_is_allowed(self):
        for command in ("git diff", "git diff --cached --stat", "git diff main...HEAD -- src/flow docs",
                        "git --no-pager log --oneline -5 origin/main..HEAD", "git show HEAD~1:AGENTS.md",
                        "git status --short --branch", "git blame -L 10,20 AGENTS.md",
                        "git ls-files --others --exclude-standard", "git merge-base main HEAD",
                        "git log --format='%h %an' -S\"two words\"", "git rev-parse HEAD^",
                        "git diff -U5 -w -M90% HEAD", "git log -p -n 3 -Gneedle", "git log -L10,20:AGENTS.md",
                        "git status -sb -uno", "git blame -w -C -L10,+5 AGENTS.md", "git ls-files -mo"):
            with self.subTest(command=command):
                self.assertIsNone(review_git.refusal(command))

    def test_other_programs_and_git_writes_are_refused(self):
        for command in ("", "git", "rm -rf src", "python tools/check_agents.py", "/usr/bin/git diff",
                        "git add .", "git commit -m x", "git checkout main", "git push", "git stash",
                        "git reset --hard", "git branch -D main", "git config user.name x",
                        "git grep -Oless x", "git -c diff.external=touch diff", "git -C .. diff",
                        "GIT_EXTERNAL_DIFF=touch git diff"):
            with self.subTest(command=command):
                self.assertTrue(review_git.refusal(command))

    def test_shell_syntax_is_refused(self):
        for command in ("git diff > review.diff", "git diff; rm x", "git diff && rm x", "git diff | tee x",
                        "git diff & rm x", "git diff\nrm x", "git diff\rrm x", "git diff $(rm x)",
                        "git diff `rm x`", 'git diff "$(rm x)"', "git diff $HOME", "git diff <(rm x)",
                        "git diff {--output=x,HEAD}", "git diff \\--output=x", "git diff 'unclosed"):
            with self.subTest(command=command):
                self.assertTrue(review_git.refusal(command))

    def test_options_that_write_or_leave_the_checkout_are_refused(self):
        # Git also accepts any unambiguous abbreviation of a long option.
        for command in ("git diff --output=x", "git log --output x", "git diff --outpu=x", 'git diff "--output=x"',
                        "git diff --no-index a b", "git diff --no-ind a b", "git diff ../other/.env x",
                        "git diff C:/other/.env x", "git diff C:../other/.env x", "git diff D:folder/x y",
                        "git diff /etc/passwd x", "git diff ~/.ssh/config x",
                        "git diff docs/../../x y", "git blame --contents x AGENTS.md", "git show --ext-diff"):
            with self.subTest(command=command):
                self.assertTrue(review_git.refusal(command))

    def test_short_options_that_open_files_are_refused(self):
        # Git prints the lines of a revision file it cannot parse. Clusters can hide the option.
        for command in ("git blame -S/etc/passwd AGENTS.md", "git blame -SC:/other/key AGENTS.md",
                        "git blame -S .env AGENTS.md", "git blame -wS../x AGENTS.md", "git blame -bS.env AGENTS.md",
                        "git diff -O../order", "git diff -wOorder", "git log -Oorder", "git ls-files -X.env -o",
                        "git ls-files -oX.env", "git status -x", "git rev-list -S.env HEAD"):
            with self.subTest(command=command):
                self.assertTrue(review_git.refusal(command))


class ReviewHook(unittest.TestCase):
    def setUp(self):
        role = check_agents.ROOT / ".claude/agents/change-reviewer.md"
        metadata, _ = check_agents.read_frontmatter(role)
        self.command = metadata["hooks"]["PreToolUse"][0]["hooks"][0]["command"]
        self.shell = find_shell()
        if not self.shell:
            self.skipTest("Git Bash or sh is unavailable")

    def run_hook(self, payload, root=check_agents.ROOT, **variables):
        environment = {**os.environ, "CLAUDE_PROJECT_DIR": str(root), "PYTHONDONTWRITEBYTECODE": "1", **variables}
        return subprocess.run([self.shell, "-c", self.command], input=payload, env=environment,
                              capture_output=True, text=True, encoding="utf-8")

    def test_hook_decisions(self):
        def bash(command):
            return json.dumps({"tool_name": "Bash", "tool_input": {"command": command}})

        self.assertEqual(self.run_hook(bash("git diff --stat")).returncode, 0)
        refused = self.run_hook(bash("git push"))
        self.assertEqual(refused.returncode, 2)
        self.assertIn("read-only", refused.stderr)

    def test_hook_failures_block_the_command(self):
        # Claude Code lets a tool call proceed when a hook exits with any other error code.
        valid = json.dumps({"tool_name": "Bash", "tool_input": {"command": "git diff"}})
        for payload in ("", "not json", "[]", "{}", '{"tool_input": {"command": 7}}'):
            with self.subTest(payload=payload):
                self.assertEqual(self.run_hook(payload).returncode, 2)
        with tempfile.TemporaryDirectory() as folder:
            self.assertEqual(self.run_hook(valid, root=folder).returncode, 2)
            self.assertEqual(self.run_hook(valid, PATH=folder).returncode, 2)


if __name__ == "__main__":
    unittest.main()
