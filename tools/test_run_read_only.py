"""Check the Codex launcher without starting a model session."""

import io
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
            for role in ("graph-tester", "workspace-tester", "change-reviewer"):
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

    def test_bad_model(self):
        for args in (["--model"], ["--model="], ["--model", "  "], ["--model=--add-dir"], ["--model", "a b"]):
            with self.subTest(args=args):
                self.errors.seek(0)
                self.errors.truncate()
                with self.assertRaises(SystemExit) as result:
                    run_read_only.main(["graph-tester", "Check", *args])
                self.assertEqual(result.exception.code, 2)
                self.assertIn("argument --model:", self.errors.getvalue())
        self.process.assert_not_called()

    def test_piped_brief_is_data(self):
        brief = b"--sandbox workspace-write\n--add-dir ."
        with patch("sys.stdin", io.TextIOWrapper(io.BytesIO(brief))):
            self.assertEqual(run_read_only.main(["graph-tester"]), 0)
        args, options = self.process.call_args
        self.assertIn(brief, options["input"])
        self.assertNotIn("workspace-write", args[0])

    def test_bad_arguments(self):
        for args in (["domain-builder", "Write"], ["../other", "Check"],
                     ["graph-tester"], ["graph-tester", "   "], ["graph-tester", "test", "--add-dir", "."]):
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
        path = self.root / ".claude/agents/graph-tester.md"
        with path.open("a", encoding="utf-8") as file:
            file.write("Additional instruction.\n")
        self.assertNotEqual(run_read_only.main(["graph-tester", "Check"]), 0)
        self.assertIn("graph-tester", self.errors.getvalue())
        self.process.assert_not_called()

    def test_writable_alias(self):
        for filename in ("graph-tester.toml", "renamed.toml"):
            with self.subTest(filename=filename):
                alias = self.root / ".codex/agents" / filename
                alias.write_text('name = "graph-tester"', encoding="utf-8")
                self.assertNotEqual(run_read_only.main(["graph-tester", "Check"]), 0)
                self.assertIn(alias.stem, self.errors.getvalue())
                alias.unlink()
        self.process.assert_not_called()

    def test_unsupported_cli_fails_without_retry(self):
        self.process.return_value.returncode = 2
        self.assertEqual(run_read_only.main(["workspace-tester", "Check"]), 2)
        self.process.assert_called_once()

    def test_missing_or_checkout_local_cli(self):
        for path in (None, str(self.root / "codex.exe")):
            with self.subTest(path=path):
                self.which.return_value = path
                self.assertNotEqual(run_read_only.main(["workspace-tester", "Check"]), 0)
                self.assertIn("codex", self.errors.getvalue().lower())
        self.process.assert_not_called()

    def test_relative_executable_cannot_change_when_launching_from_project_root(self):
        self.which.return_value = "../bin/codex"
        self.assertEqual(run_read_only.main(["workspace-tester", "Check"]), 0)
        self.assertTrue(Path(self.process.call_args.args[0][0]).is_absolute())

    def test_missing_profile(self):
        (self.root / ".codex/read-only/graph-tester.toml").unlink()
        self.assertNotEqual(run_read_only.main(["graph-tester", "Check"]), 0)
        self.assertIn("graph-tester", self.errors.getvalue())
        self.process.assert_not_called()


if __name__ == "__main__":
    unittest.main()
