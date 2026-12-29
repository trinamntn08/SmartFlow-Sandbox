"""Check the Codex launcher without starting a model session."""

import io
import json
from pathlib import Path
import shutil
import tempfile
import tomllib
import unittest
from unittest.mock import patch

import check_agents
import run_read_only


class ReadOnlyLaunch(unittest.TestCase):
    def setUp(self):
        # Windows can report a shortened temporary path. The real checkout root is always resolved.
        self.root = Path(self.enterContext(tempfile.TemporaryDirectory())).resolve()
        for pattern in ("AGENTS.md", ".codex/agents/*.toml", ".codex/read-only/*.toml",
                        ".agents/plugins/*/agents/*.md", ".claude/agents/*.md"):
            for source in check_agents.ROOT.glob(pattern):
                copy = self.root / source.relative_to(check_agents.ROOT)
                copy.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(source, copy)
        self.enterContext(patch.object(check_agents, "ROOT", self.root))
        self.enterContext(patch.object(run_read_only, "ROOT", self.root))
        self.which = self.enterContext(patch("shutil.which", return_value=str(self.root.parent / "codex.exe")))
        self.process = self.enterContext(patch("subprocess.run"))
        self.process.return_value.returncode = 0
        self.errors = self.enterContext(patch("sys.stderr", new_callable=io.StringIO))

    def test_isolated_launch(self):
        for platform in ("linux", "win32"):
            for role in ("domain-tester", "ui-tester", "change-reviewer"):
                with self.subTest(platform=platform, role=role), patch("sys.platform", platform):
                    self.process.reset_mock()
                    self.assertEqual(run_read_only.main([role, "Check café"]), 0)
                    self.process.assert_called_once()
                    args, options = self.process.call_args
                    command = args[0]
                    self.assertEqual(options["cwd"], self.root)
                    self.assertFalse(options.get("shell"))
                    prompt = options["input"].decode("utf-8")
                    profile = self.root / ".codex/read-only" / f"{role}.toml"
                    settings = tomllib.loads(profile.read_text(encoding="utf-8"))
                    self.assertIn(settings["developer_instructions"].strip(), prompt)
                    self.assertIn("Check café", prompt)
                    expected = ["exec", "-c", 'approval_policy="never"']
                    if platform == "win32":
                        expected += ["-c", "windows.sandbox=mxc"]
                    expected += ["--sandbox", "read-only", "--ephemeral",
                                 "--ignore-user-config", "--ignore-rules"]
                    for feature in ("multi_agent", "multi_agent_v2", "apps", "plugins", "hooks",
                                    "computer_use", "skill_mcp_dependency_install"):
                        expected += ["--disable", feature]
                    self.assertEqual(command[1:], expected + ["-c", 'web_search="disabled"', "-"])

    def test_model_choice_changes_nothing_else(self):
        self.assertEqual(run_read_only.main(["change-reviewer", "Check"]), 0)
        default = self.process.call_args.args[0]
        model = ["--model", "example-5.1"]
        # Python 3.11 can lose an assignment that follows an option.
        for args in ([*model, "change-reviewer", "Check"], ["change-reviewer", *model, "Check"],
                     ["change-reviewer", "Check", *model]):
            with self.subTest(args=args):
                self.process.reset_mock()
                self.assertEqual(run_read_only.main(args), 0)
                self.assertTrue(self.process.call_args.kwargs["input"].endswith(b"Assignment:\nCheck\n"))
                command = list(self.process.call_args.args[0])
                position = command.index("--model")
                self.assertEqual(command[position:position + 2], model)
                del command[position:position + 2]
                self.assertEqual(command, default)

    def usage(self, *events, code=0):
        self.process.return_value.stdout = b"\n".join(
            event if isinstance(event, bytes) else json.dumps(event).encode() for event in events)
        self.process.return_value.returncode = code
        with patch("sys.stdout", new_callable=io.StringIO) as output, \
                patch("time.monotonic", side_effect=[10, 12.5]):
            self.assertEqual(run_read_only.main(["domain-tester", "--usage", "Private brief"]), code)
        return output.getvalue(), self.errors.getvalue()

    def test_usage_reports_only_the_answer_and_metrics(self):
        output, errors = self.usage(
            {"type": "item.completed", "item": {"type": "agent_message", "text": "Progress"}},
            {"type": "item.completed", "item": {"type": "command_execution", "aggregated_output": "Private"}},
            {"type": "item.completed", "item": {"type": "agent_message", "text": "Final café"}},
            {"type": "turn.completed", "usage": {"input_tokens": 125, "cached_input_tokens": 100,
                                                 "output_tokens": 15, "reasoning_output_tokens": 4}})
        self.assertEqual(output, "Final café\n")
        self.assertEqual(errors, "domain-tester: 2.5s elapsed, 25 new input, 100 cached input, 15 output tokens\n")
        command = list(self.process.call_args.args[0])
        command.remove("--json")
        self.assertEqual(command, run_read_only.codex_command())
        self.assertEqual(self.process.call_args.kwargs["stdout"], run_read_only.subprocess.PIPE)
        self.assertIn(b"Private brief", self.process.call_args.kwargs["input"])

    def test_usage_missing_or_invalid_counts(self):
        for usage in (None, {}, {"input_tokens": 5, "cached_input_tokens": 6, "output_tokens": 0},
                      {"input_tokens": 5, "cached_input_tokens": 0, "output_tokens": -1}):
            with self.subTest(usage=usage):
                self.errors.seek(0)
                self.errors.truncate()
                output, errors = self.usage(
                    b"Private invalid line",
                    {"type": "item.completed", "item": {"type": "agent_message", "text": "OK"}},
                    {"type": "turn.completed", "usage": usage})
                self.assertEqual(output, "OK\n")
                self.assertEqual(errors, "domain-tester: 2.5s elapsed, tokens unavailable\n")

    def test_usage_preserves_cli_failure_without_retry(self):
        output, errors = self.usage(
            {"type": "item.completed", "item": {"type": "agent_message", "text": "Still checking"}},
            {"type": "turn.failed", "error": {"message": "Login required", "extra": "Private"}}, code=3)
        self.assertEqual(output, "")
        self.assertIn("Login required", errors)
        self.assertNotIn("Private", errors)
        self.assertIn("domain-tester: 2.5s elapsed, tokens unavailable", errors)
        self.process.assert_called_once()

    def test_bad_model(self):
        for args in (["--model"], ["--model="], ["--model", "  "], ["--model=--add-dir"], ["--model", "a b"]):
            with self.subTest(args=args):
                self.errors.seek(0)
                self.errors.truncate()
                with self.assertRaises(SystemExit) as result:
                    run_read_only.main(["domain-tester", "Check", *args])
                self.assertEqual(result.exception.code, 2)
                self.assertIn("argument --model:", self.errors.getvalue())
        self.process.assert_not_called()

    def test_piped_brief_is_data(self):
        brief = b"--sandbox workspace-write\n--add-dir ."
        with patch("sys.stdin", io.TextIOWrapper(io.BytesIO(brief))):
            self.assertEqual(run_read_only.main(["domain-tester"]), 0)
        args, options = self.process.call_args
        self.assertIn(brief, options["input"])
        self.assertNotIn("workspace-write", args[0])

    def test_bad_arguments(self):
        for args in (["domain-builder", "Write"], ["../other", "Check"],
                     ["domain-tester"], ["domain-tester", "   "], ["domain-tester", "test", "--add-dir", "."]):
            with self.subTest(args=args), patch("sys.stdin", io.TextIOWrapper(io.BytesIO())):
                with self.assertRaises(SystemExit) as result:
                    run_read_only.main(args)
                self.assertEqual(result.exception.code, 2)
        self.process.assert_not_called()

    def test_stale_profile(self):
        profile = self.root / ".codex/read-only/change-reviewer.toml"
        profile.write_text('name = "different"', encoding="utf-8")
        self.assertNotEqual(run_read_only.main(["change-reviewer", "Check"]), 0)
        self.assertIn("change-reviewer", self.errors.getvalue())
        self.process.assert_not_called()

    def test_other_client_drift_prevents_launch(self):
        path = self.root / ".claude/agents/domain-tester.md"
        with path.open("a", encoding="utf-8") as file:
            file.write("Additional instruction.\n")
        self.assertNotEqual(run_read_only.main(["domain-tester", "Check"]), 0)
        self.assertIn("domain-tester", self.errors.getvalue())
        self.process.assert_not_called()

    def test_writable_alias(self):
        for filename in ("domain-tester.toml", "renamed.toml"):
            with self.subTest(filename=filename):
                alias = self.root / ".codex/agents" / filename
                alias.write_text('name = "domain-tester"', encoding="utf-8")
                self.assertNotEqual(run_read_only.main(["domain-tester", "Check"]), 0)
                self.assertIn(alias.stem, self.errors.getvalue())
                alias.unlink()
        self.process.assert_not_called()

    def test_unsupported_cli_fails_without_retry(self):
        self.process.return_value.returncode = 2
        self.assertEqual(run_read_only.main(["ui-tester", "Check"]), 2)
        self.process.assert_called_once()

    def test_missing_or_checkout_local_cli(self):
        for path in (None, str(self.root / "codex.exe")):
            with self.subTest(path=path):
                self.which.return_value = path
                self.assertNotEqual(run_read_only.main(["ui-tester", "Check"]), 0)
                self.assertIn("codex", self.errors.getvalue().lower())
        self.process.assert_not_called()

    def test_relative_executable_cannot_change_when_launching_from_project_root(self):
        self.which.return_value = "../bin/codex"
        self.assertEqual(run_read_only.main(["ui-tester", "Check"]), 0)
        self.assertTrue(Path(self.process.call_args.args[0][0]).is_absolute())

    def test_missing_profile(self):
        (self.root / ".codex/read-only/domain-tester.toml").unlink()
        self.assertNotEqual(run_read_only.main(["domain-tester", "Check"]), 0)
        self.assertIn("domain-tester", self.errors.getvalue())
        self.process.assert_not_called()


if __name__ == "__main__":
    unittest.main()
