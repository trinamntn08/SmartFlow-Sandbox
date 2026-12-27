"""Run the generator CLI against disposable templates and project checkouts."""

from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import tomllib
import unittest

import check_agents


class GeneratorTests(unittest.TestCase):
    def setUp(self):
        base = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.first, self.second = base / "first", base / "second"
        source = self.first / "tools/agent_config"
        shutil.copytree(Path(__file__).parent / "agent_config", source,
                        ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
        self.script = source / "generate.py"
        self.role = ('description = "Review {{project}}"\n'
                     'instructions = "Read {{slug}}-tdd and check #{{checks}}."\n')
        roles = "".join(f"[{name}]\n" + self.role for name in sorted(check_agents.ROLES))
        (source / "roles.toml").write_bytes(roles.encode())
        (source / "roles.md").write_text("Roles in {{project}}\n", encoding="utf-8")
        (source / "skills/tdd.md").write_text(
            '---\nname: "{{slug}}-tdd"\ndescription: "Test {{project}}"\n---\n\nSee #{{git}}.\n',
            encoding="utf-8")
        (source / "files/.codex/config.toml.in").write_text("cap = 3\n", encoding="utf-8")
        for root in (self.first, self.second):
            (root / "docs/agents").mkdir(parents=True)
            (root / "docs/agents/project.toml").write_text(
                f'slug = "{root.name}"\nproject = "{root.name.title()}"\n'
                'checks = "run-checks"\ngit = "git-rules"\n', encoding="utf-8")
            (root / "AGENTS.md").write_bytes(
                b"Local {{slug}}\r\n<!-- shared-agents:start -->\r\nOld\r\n"
                b"<!-- shared-agents:end -->\r\nPersonal rules.")
            (root / ".claude").mkdir()
            (root / ".claude/settings.json").write_text("{}\n", encoding="utf-8")

    def generate(self, *args, success=True):
        result = subprocess.run([sys.executable, self.script, *args], cwd=self.second,
                                capture_output=True, text=True, encoding="utf-8")
        log = result.stdout + result.stderr
        self.assertEqual(result.returncode == 0, success, log)
        return log

    def test_two_projects_from_one_source(self):
        self.generate(self.first, self.second)
        for root in (self.first, self.second):
            name = root.name
            self.assertEqual((root / "AGENTS.md").read_bytes(),
                             b"Local {{slug}}\r\n<!-- shared-agents:start -->\r\nRoles in "
                             + name.title().encode() + b"\r\n<!-- shared-agents:end -->\r\nPersonal rules.")
            self.assertEqual((root / ".claude/settings.json").read_bytes(), b"{}\n")
            self.assertTrue((root / "CLAUDE.md").is_file())
            self.assertFalse((root / "CLAUDE.md.in").exists())
            codex = tomllib.loads((root / ".codex/agents/change-reviewer.toml").read_text())
            self.assertEqual(codex["developer_instructions"].strip(), f"Read {name}-tdd and check #run-checks.")
            for folder in (".claude", ".gemini", f".agents/plugins/{name}"):
                meta, body = check_agents.read_frontmatter(root / folder / "agents/change-reviewer.md")
                self.assertEqual(meta["description"], f"Review {name.title()}")
                self.assertEqual(body, codex["developer_instructions"].strip())
            skill = f"skills/{name}-tdd/SKILL.md"
            shared, body = check_agents.read_frontmatter(root / ".agents" / skill)
            wrapper, link = check_agents.read_frontmatter(root / ".claude" / skill)
            self.assertEqual(shared, wrapper)
            self.assertEqual(body, "See #git-rules.")
            self.assertIn(f"(../../../.agents/{skill})", link)
        self.generate("--check", self.first, self.second)

    def test_check_reports_all_changes_without_repair(self):
        self.generate()
        config = self.first / ".codex/config.toml"
        role = self.first / ".gemini/agents/change-reviewer.md"
        self.assertEqual(config.read_bytes(), b"cap = 3\n")
        config.write_bytes(b"cap = 99\n")
        role.unlink()
        log = self.generate("--check", success=False)
        self.assertIn("config.toml", log)
        self.assertIn("change-reviewer.md", log)
        self.assertEqual(config.read_bytes(), b"cap = 99\n")
        self.assertFalse(role.exists())
        self.generate()
        self.generate("--check")

    def test_missing_source_is_an_error_even_when_outputs_exist(self):
        self.generate()
        config = self.first / ".codex/config.toml"
        for name, missing in (("skills/tdd.md", "tdd.md"), ("files/CLAUDE.md.in", "CLAUDE.md.in"),
                              ("roles.toml", "ui-builder")):
            with self.subTest(name=name):
                path = self.script.parent / name
                original = path.read_bytes()
                if name == "roles.toml":
                    path.write_bytes(original.replace(("[ui-builder]\n" + self.role).encode(), b""))
                else:
                    path.unlink()
                try:
                    self.assertIn(missing, self.generate("--check", success=False))
                    config.unlink()
                    self.assertIn(missing, self.generate(success=False))
                    self.assertFalse(config.exists())
                finally:
                    path.write_bytes(original)
                    self.generate()

    def test_invalid_target_prevents_writes_to_both(self):
        for file, before, after in (("AGENTS.md", "shared-agents:end", "shared-agents:start"),
                                    ("docs/agents/project.toml", '"second"', '"../outside"')):
            with self.subTest(file=file):
                path = self.second / file
                original = path.read_bytes()
                path.write_bytes(original.replace(before.encode(), after.encode()))
                self.generate(self.first, self.second, success=False)
                self.assertFalse((self.first / ".codex").exists())
                path.write_bytes(original)

    def test_static_template_cannot_overwrite_local_guide(self):
        guide = self.first / "AGENTS.md"
        original = guide.read_bytes()
        (self.script.parent / "files/AGENTS.md.in").write_bytes(b"Conflicting template.\n")
        self.generate(success=False)
        self.assertEqual(guide.read_bytes(), original)

    def test_static_templates_cannot_replace_project_files_or_user_overrides(self):
        for name in ("docs/agents/project.md", ".claude/settings.json", ".agents/plugins/first/plugin.json",
                     ".claude/settings.local.json", ".gemini/settings.local.json", "CLAUDE.local.md"):
            with self.subTest(name=name):
                local = self.first / name
                local.parent.mkdir(parents=True, exist_ok=True)
                local.write_bytes(b"Local settings.\n")
                template = self.script.parent / "files" / (name + ".in")
                template.parent.mkdir(parents=True, exist_ok=True)
                template.write_bytes(b"Unexpected template.\n")
                try:
                    self.assertIn(local.name, self.generate(success=False))
                    self.assertEqual(local.read_bytes(), b"Local settings.\n")
                finally:
                    template.unlink()

    def test_ignore_local_bytecode(self):
        cache = self.script.parent / "files/tools/__pycache__"
        cache.mkdir(parents=True)
        (cache / "check_agents.pyc").write_bytes(b"\xff")
        self.generate()
        self.assertFalse((self.first / "tools/__pycache__").exists())

    def test_refuse_redirected_output_directory(self):
        try:
            (self.first / ".codex").symlink_to(self.second, target_is_directory=True)
        except OSError as error:
            self.skipTest(str(error))
        self.generate(success=False)
        self.assertFalse((self.second / "config.toml").exists())
