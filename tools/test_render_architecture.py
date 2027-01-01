"""Exercise the local architecture renderer through its CLI."""

import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


RENDERER = Path(__file__).with_name("render_architecture.py")


class ArchitectureRendererTests(unittest.TestCase):
    def setUp(self):
        self.root = Path(self.enterContext(tempfile.TemporaryDirectory())).resolve()
        self.git_env = {key: value for key, value in os.environ.items() if not key.startswith("GIT_")}
        self.init_repo(self.root)
        self.ignore = self.root / ".gitignore"
        self.ignore.write_text(".tmp/\n", encoding="utf-8")
        self.scratch = self.root / ".tmp"
        self.model = {
            "title": "Configuration <overview>",
            "summary": "From shared rules to client skills \u2192",
            "modules": [
                {"id": "source", "name": "Shared rules", "description": "Holds the skill text.",
                 "sources": ["tools/agent_config/roles.md"]},
                {"id": "build", "name": "Generator", "description": "Writes each client's skill.",
                 "sources": ["tools/generate.py"]},
            ],
            "connections": [{"from": "source", "to": "build", "label": "supplies instructions"}],
        }

    def init_repo(self, path):
        subprocess.run(["git", "init", "-q", "--template="], cwd=path, check=True,
                       capture_output=True, env=self.git_env)

    def run_renderer(self, model=None, *, renderer=RENDERER, env=None):
        data = json.dumps(self.model if model is None else model, ensure_ascii=False)
        return subprocess.run([sys.executable, "-I", "-B", str(renderer)], input=data.encode("utf-8"),
                              cwd=self.root, capture_output=True, env=self.git_env if env is None else env)

    def test_creates_an_offline_page_and_preserves_a_previous_view(self):
        first = self.run_renderer()
        self.assertEqual(first.returncode, 0, first.stderr.decode("utf-8"))
        path = self.root / first.stdout.decode("utf-8").strip()
        self.assertEqual(path.parent, self.scratch)
        self.assertEqual(path.suffix, ".html")
        html = path.read_text(encoding="utf-8")
        self.assertIn("Configuration &lt;overview&gt;", html)
        self.assertIn("client skills \u2192", html)
        self.assertIn('<details id="module-1">', html)
        self.assertIn('href="#module-2"', html)
        self.assertIn("supplies instructions", html)
        self.assertIn("tools/generate.py", html)
        self.assertNotIn("<script", html)
        self.assertNotIn("https://", html)

        self.model["title"] = "Second view"
        second = self.run_renderer()
        self.assertEqual(second.returncode, 0, second.stderr.decode("utf-8"))
        second_path = self.root / second.stdout.decode("utf-8").strip()
        self.assertNotEqual(second_path, path)
        self.assertIn("Second view", second_path.read_text(encoding="utf-8"))
        self.assertEqual(path.read_text(encoding="utf-8"), html)

    def test_invalid_input_leaves_existing_files_intact(self):
        self.scratch.mkdir()
        existing = self.scratch / "existing.html"
        existing.write_bytes(b"Keep this")
        invalid = (
            {**self.model, "modules": []},
            {**self.model, "modules": [self.model["modules"][0]] * 2},
            {**self.model, "connections": [{"from": "source", "to": "other", "label": "reads"}]},
            {**self.model, "modules": [{**self.model["modules"][0], "sources": ["../outside.md"]}]},
        )
        for model in invalid:
            with self.subTest(model=model):
                result = self.run_renderer(model)
                self.assertEqual(result.returncode, 1)
                self.assertEqual(result.stdout, b"")
                self.assertIn(b"Could not render architecture", result.stderr)
                self.assertEqual(list(self.scratch.iterdir()), [existing])
                self.assertEqual(existing.read_bytes(), b"Keep this")

    def test_unignored_scratch_path_receives_no_output(self):
        self.ignore.write_text("!.tmp/\n", encoding="utf-8")
        result = self.run_renderer()
        self.assertEqual(result.returncode, 1)
        self.assertIn(b"ignore", result.stderr)
        self.assertFalse(self.scratch.exists())

    def test_git_overrides_cannot_validate_another_checkout(self):
        self.ignore.write_text("!.tmp/\n", encoding="utf-8")
        other = self.root / "other"
        other.mkdir()
        self.init_repo(other)
        (other / ".gitignore").write_text(".tmp/\n", encoding="utf-8")
        env = {**self.git_env, "GIT_DIR": str(other / ".git"), "GIT_WORK_TREE": str(other)}
        result = self.run_renderer(env=env)
        self.assertEqual(result.returncode, 1)
        self.assertIn(b"override", result.stderr)
        self.assertFalse(self.scratch.exists())

    def test_cli_uses_the_standard_library_with_adjacent_project_modules(self):
        renderer = self.root / "render_architecture.py"
        renderer.write_bytes(RENDERER.read_bytes())
        (self.root / "html.py").write_text('raise RuntimeError("Project module imported")\n', encoding="utf-8")
        result = self.run_renderer(renderer=renderer)
        self.assertEqual(result.returncode, 0, result.stderr.decode("utf-8"))

    def test_scratch_path_must_be_a_directory(self):
        self.scratch.write_bytes(b"Keep this")
        result = self.run_renderer()
        self.assertEqual(result.returncode, 1)
        self.assertIn(b"Could not render architecture", result.stderr)
        self.assertEqual(self.scratch.read_bytes(), b"Keep this")


if __name__ == "__main__":
    unittest.main()
