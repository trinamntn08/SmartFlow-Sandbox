from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from ci_checks import required_checks

SCRIPT = Path(__file__).with_name("ci_checks.py").resolve()


class CiChecks(unittest.TestCase):
    def test_selects_checks_for_the_changed_inputs(self):
        cases = [
            (["docs/architecture.md", "tools/test_generate_agents.py"], set()),
            (["sdk/typescript/build.mjs"], {"portable"}),
            (["src/app/desktop/main.cpp"], {"native"}),
            (["src/log/panel/logPanelWidget.cpp"], {"native", "installed"}),
            (["python/smartflow/__init__.py"], {"native", "installed"}),
            (["src/flow/execution/portableRun.cpp"], {"native", "portable", "installed"}),
            (["tests/fixtures/example.graph.json"], {"native", "portable", "installed"}),
            (["unknown.input"], {"native", "portable", "installed"}),
            (["sdk/typescript/build.mjs", "src/app/desktop/main.cpp"], {"native", "portable"}),
        ]
        for paths, expected in cases:
            with self.subTest(paths=paths):
                self.assertEqual(required_checks(paths), expected)

    def test_cli_classifies_parent_diff_and_uses_both_rename_paths(self):
        with tempfile.TemporaryDirectory() as root:
            repository = Path(root)

            def git(*args):
                subprocess.run(
                    ["git", "-c", "user.name=CI", "-c", "user.email=ci@example.invalid", *args],
                    cwd=repository, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
                )

            def selected(base):
                output = subprocess.check_output(
                    [sys.executable, "-B", str(SCRIPT), "--base", base],
                    cwd=repository, text=True,
                )
                return {
                    name for name, value in (line.split("=") for line in output.splitlines())
                    if value == "true"
                }

            git("init", "--quiet")
            native = repository / "src/log/report.cpp"
            native.parent.mkdir(parents=True)
            native.write_text("unchanged", encoding="utf-8")
            git("add", ".")
            git("commit", "-m", "Native baseline")

            docs = repository / "docs"
            docs.mkdir()
            (docs / "guide.md").write_text("guide", encoding="utf-8")
            git("add", ".")
            git("commit", "-m", "Docs only")
            self.assertEqual(selected("HEAD^1"), set())

            (repository / "README.md").write_text("packaged", encoding="utf-8")
            git("add", "README.md")
            git("commit", "-m", "Add packaged README")
            self.assertEqual(selected("HEAD^1"), set())
            git("rm", "README.md")
            git("commit", "-m", "Remove packaged README")
            self.assertEqual(selected("HEAD^1"), {"native", "portable", "installed"})

            git("mv", "src/log/report.cpp", "docs/report.md")
            git("commit", "-m", "Move native input")
            self.assertEqual(selected("HEAD^1"), {"native", "installed"})

            self.assertEqual(selected("missing-parent"), {"native", "portable", "installed"})
            self.assertEqual(selected(""), {"native", "portable", "installed"})


if __name__ == "__main__":
    unittest.main()
