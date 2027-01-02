"""Run the generator CLI against disposable templates and project checkouts."""

from contextlib import redirect_stderr, redirect_stdout
from io import StringIO
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
import tempfile
import tomllib
import unittest
from unittest.mock import patch

import check_agents


class GeneratorTests(unittest.TestCase):
    def setUp(self):
        # The tools report resolved paths. A temporary folder can have a short Windows name.
        base = Path(self.enterContext(tempfile.TemporaryDirectory())).resolve()
        self.first, self.second = base / "first", base / "second"
        source = self.first / "tools/agent_config"
        shutil.copytree(Path(__file__).parent / "agent_config", source,
                        ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
        for script in Path(__file__).parent.glob("*.py"):
            shutil.copyfile(script, source.parent / script.name)
        self.script = source / "generate.py"
        self.role = ('description = "Review {{project}}"\n'
                     'instructions = "Read {{slug}}-implement and check #{{checks}}."\n')
        roles = "".join(f"[{name}]\n" + self.role for name in ("developer", "tester", "reviewer"))
        (source / "roles.toml").write_bytes(roles.encode())
        (source / "roles.md").write_text("Roles in {{project}}\n", encoding="utf-8")
        (source / "skills/implement.md").write_text(
            '---\nname: "{{slug}}-implement"\ndescription: "Test {{project}}"\n---\n\nSee #{{git}}.\n',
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
            (root / ".claude/settings.json").write_bytes(b"{}\n")

    def generate(self, *args, success=True):
        result = subprocess.run([sys.executable, self.script, *args], cwd=self.second,
                                capture_output=True, text=True, encoding="utf-8")
        log = result.stdout + result.stderr
        self.assertEqual(result.returncode == 0, success, log)
        self.assertNotIn("Traceback", log)  # A crash is not a refusal.
        return log

    def test_two_projects_from_one_source(self):
        self.generate(self.first, self.second)
        for script in ("agent_usage.py", "test_agent_usage.py", "test_codex_usage.py",
                       "render_architecture.py", "test_render_architecture.py"):
            self.assertTrue((self.second / "tools" / script).is_file(), f"Missing generated tool {script}")
            self.assertEqual((self.second / "tools" / script).read_text(encoding="utf-8"),
                             (self.first / "tools" / script).read_text(encoding="utf-8"))
        for root in (self.first, self.second):
            name = root.name
            self.assertEqual((root / "AGENTS.md").read_bytes(),
                             b"Local {{slug}}\r\n<!-- shared-agents:start -->\r\nRoles in "
                             + name.title().encode() + b"\r\n<!-- shared-agents:end -->\r\nPersonal rules.")
            self.assertEqual((root / ".claude/settings.json").read_bytes(), b"{}\n")
            self.assertTrue((root / "CLAUDE.md").is_file())
            self.assertFalse((root / "CLAUDE.md.in").exists())
            self.assertTrue((root / "tools/run_read_only.py").is_file())
            self.assertTrue((root / "tools/test_run_read_only.py").is_file())
            codex = tomllib.loads((root / ".codex/read-only/reviewer.toml").read_text())
            self.assertEqual(codex["developer_instructions"].strip(), f"Read {name}-implement and check #run-checks.")
            for folder in (".claude", f".agents/plugins/{name}"):
                meta, body = check_agents.read_frontmatter(root / folder / "agents/reviewer.md")
                self.assertEqual(meta["description"], f"Review {name.title()}")
                self.assertEqual(body, codex["developer_instructions"].strip())
            skill = f"skills/{name}-implement/SKILL.md"
            shared, body = check_agents.read_frontmatter(root / ".agents" / skill)
            self.assertEqual(shared["name"], f"{name}-implement")
            self.assertEqual(body, "See #git-rules.")
            # Claude gets the whole skill. Both folders have the same depth, so relative links work in each.
            self.assertEqual((root / ".claude" / skill).read_bytes(), (root / ".agents" / skill).read_bytes())
        self.generate("--check", self.first, self.second)

    def test_clang_format_default_and_local_overrides(self):
        style = self.first / ".clang-format"
        alternate = self.second / "_clang-format"
        local = b"BasedOnStyle: Google\r\n"
        alternate.write_bytes(local)
        self.assertIn(str(style), self.generate("--check", self.first, self.second, success=False))
        self.assertFalse(style.exists())
        self.generate(self.first, self.second)
        default = (self.script.parent / "files/.clang-format.in").read_bytes()
        self.assertEqual(style.read_bytes(), default.replace(b"\r\n", b"\n"))
        self.assertIn(b"BreakBeforeBraces: Allman", default)
        style.write_bytes(local)
        self.generate("--check", self.first, self.second)
        self.generate(self.first, self.second)
        self.assertEqual(style.read_bytes(), local)
        self.assertEqual(alternate.read_bytes(), local)
        self.assertFalse((self.second / ".clang-format").exists())

    def test_invalid_clang_format_path_blocks_all_writes(self):
        outside = self.first / "local.txt"
        outside.write_bytes(b"Local settings.\n")
        style = self.second / ".clang-format"
        style.hardlink_to(outside)
        self.assertIn(str(style), self.generate(self.first, self.second, success=False))
        self.assertEqual(outside.read_bytes(), b"Local settings.\n")
        style.unlink()
        alternate = self.second / "_clang-format"
        alternate.mkdir()
        self.assertIn(str(alternate), self.generate(self.first, self.second, success=False))
        self.assertFalse((self.first / ".codex").exists())

    def test_developer_roles_and_tool_permissions(self):
        self.generate()
        readers = {"tester", "reviewer"}
        writers = {"developer"}
        for directory, roles in (("agents", writers), ("read-only", readers)):
            folder = self.first / ".codex" / directory
            self.assertEqual({path.stem for path in folder.glob("*.toml")}, roles)
        for role in sorted(writers | readers):
            with self.subTest(role=role):
                claude, plugin = (check_agents.read_frontmatter(
                    self.first / client / f"agents/{role}.md")[0]
                    for client in (".claude", ".agents/plugins/first"))
                if role in readers:
                    self.assertEqual(claude["tools"], "Read, Glob, Grep, Bash")
                    self.assertIn("review_git.py", str(claude["hooks"]["PreToolUse"]))
                    self.assertEqual(plugin["tools"], ["read_file", "grep_search", "find_by_name", "list_dir",
                                                       "send_message"])
                    self.assertIs(plugin["excludeDefaultComponents"], True)
                else:
                    claude_tools = {"Read", "Edit", "Write", "Bash", "Glob", "Grep", "WebFetch", "WebSearch"}
                    plugin_tools = {"read_file", "edit_file", "write_file", "run_command", "manage_task", "search_web"}
                    self.assertEqual(set(claude["tools"].split(", ")), claude_tools)
                    self.assertEqual(set(plugin["tools"]), plugin_tools)

    def test_workflows_and_references(self):
        self.generate()
        for directory in (".claude/skills", ".agents/skills"):
            skills = {path.parent.name for path in (self.first / directory).glob("*/SKILL.md")}
            self.assertEqual(skills, {"first-explain", "first-implement", "first-orchestrate", "first-review", "first-test"})
        for guide in ("ui", "data", "testing"):
            self.assertTrue((self.first / f"docs/agents/{guide}.md").is_file())

    def test_project_receives_visual_explanation_defaults(self):
        source_roles = Path(__file__).parent / "agent_config/roles.md"
        shutil.copyfile(source_roles, self.script.parent / "roles.md")
        self.generate(self.second)

        guide = (self.second / "AGENTS.md").read_text(encoding="utf-8")
        self.assertIn("use Archify by default", guide)
        workflow = (self.second / "docs/agents/workflow.md").read_text(encoding="utf-8")
        self.assertIn("interactive diagram by default", workflow)
        for client in (".claude", ".agents"):
            skill = self.second / client / "skills/second-explain/SKILL.md"
            body = skill.read_text(encoding="utf-8")
            self.assertIn("native interactive diagram", body)
            self.assertIn("text-only", body)
            self.assertIn("Archify is unavailable", body)

    def test_project_receives_worktree_automation_and_instructions(self):
        self.generate(self.second)
        for name in ("task_worktree.py", "test_task_worktree.py"):
            self.assertTrue((self.second / "tools" / name).is_file(), name)
        workflow = (self.second / "docs/agents/workflow.md").read_text(encoding="utf-8")
        for command in ("acquire", "pause", "release", "status"):
            self.assertIn(f"tools/task_worktree.py {command}", workflow)
        for client in (".claude", ".agents"):
            skill = self.second / client / "skills/second-orchestrate/SKILL.md"
            self.assertIn("workflow.md#task-worktrees", skill.read_text(encoding="utf-8"))

    def test_retired_skill_paths_block_writes_but_preserve_local_skills(self):
        local = self.second / ".agents/skills/local-test/SKILL.md"
        local.parent.mkdir(parents=True)
        local.write_bytes(b"Local guidance.\n")
        for folder in (".agents", ".claude"):
            for name in ("tdd", "deliver-feature", "review-change"):
                with self.subTest(folder=folder, name=name):
                    stale = self.second / folder / f"skills/second-{name}/SKILL.md"
                    stale.parent.mkdir(parents=True, exist_ok=True)
                    stale.write_bytes(b"Old rules.\n")
                    self.assertIn(str(stale), self.generate(self.first, self.second, success=False))
                    self.assertFalse((self.first / ".codex").exists())
                    self.assertEqual(stale.read_bytes(), b"Old rules.\n")
                    stale.unlink()
        self.generate(self.first, self.second)
        self.assertEqual(local.read_bytes(), b"Local guidance.\n")

    def test_unexpected_roles_block_both_projects_without_deleting_local_files(self):
        self.generate(self.first, self.second)
        names = (".codex/agents/domain-tester.toml", ".codex/agents/alias.toml",
                 ".codex/read-only/extra.toml", ".claude/agents/alias.md",
                 ".agents/plugins/second/agents/alias.md")
        original = b'name = "domain-tester"\n'
        for name in names:
            (self.second / name).write_bytes(original)
        check = self.generate("--check", self.second, success=False)
        config = self.first / ".codex/config.toml"
        config.unlink()
        update = self.generate(self.first, self.second, success=False)
        self.assertFalse(config.exists())
        for name in names:
            self.assertIn(str(Path(name)), check)
            self.assertIn(str(Path(name)), update)
            self.assertEqual((self.second / name).read_bytes(), original)

    def test_old_plugin_cannot_keep_restricted_roles_after_slug_change(self):
        self.generate()
        plugins = self.first / ".agents/plugins"
        other = plugins / "another/agents/helper.md"
        other.parent.mkdir(parents=True)
        helper = b"---\nname: helper\n---\nExample\nname: change-reviewer\n"
        other.write_bytes(helper)
        self.generate("--check")
        previous = plugins / "old-slug/agents"
        previous.mkdir(parents=True)
        reviewer = (plugins / "first/agents/reviewer.md").read_bytes()
        stale = {
            "renamed.md": reviewer.replace(b'"send_message"', b'"run_command"'),
            "domain-tester.md": b"---\nname: other\ntools: [run_command]\n---\n",
            "alias.md": b"---\nname: 'ui-tester'\ntools: [run_command]\n---\n",
            "legacy.md": b"---\nname: 'graph-tester'\ntools: [run_command]\n---\n",
            "workspace-tester.md": b"---\nname: other\ntools: [run_command]\n---\n",
            "change-reviewer.md": b"---\nname: other\ntools: [run_command]\n---\n",
        }
        for name, content in stale.items():
            (previous / name).write_bytes(content)
        for args in (("--check",), ()):
            with self.subTest(args=args):
                log = self.generate(*args, success=False)
                for name, content in stale.items():
                    self.assertIn(str(Path("old-slug/agents") / name), log)
                    self.assertEqual((previous / name).read_bytes(), content)
                self.assertNotIn(other.name, log)
                self.assertEqual(other.read_bytes(), helper)

    def test_role_source_cannot_add_fields_or_split_metadata(self):
        source = self.script.parent / "roles.toml"
        original = source.read_bytes()
        for value in (b'"Review"\ntools = ["Bash"]', b'"Review\\u0085tools: Bash"', b'""', b'123'):
            with self.subTest(value=value):
                source.write_bytes(original.replace(b'"Review {{project}}"', value, 1))
                self.assertIn("roles.toml", self.generate(success=False))
                self.assertFalse((self.first / ".codex").exists())

    def test_role_prose_round_trips_as_data(self):
        source = self.script.parent / "roles.toml"
        prose = (r'description = "Review \"quotes\"\ntools: Bash"' + "\n"
                 r'instructions = "Path C:\\flow\n\"\"\"\nmodel = \"other\""' + "\n")
        source.write_bytes(source.read_bytes().replace(self.role.encode(), prose.encode()))
        self.generate()
        codex = tomllib.loads((self.first / ".codex/agents/developer.toml").read_text())
        self.assertEqual(set(codex), {"name", "description", "developer_instructions"})
        self.assertEqual(codex["developer_instructions"].strip(), 'Path C:\\flow\n"""\nmodel = "other"')
        header, body = check_agents.read_frontmatter(self.first / ".claude/agents/developer.md")
        self.assertEqual(header["description"], 'Review "quotes"\ntools: Bash')
        self.assertEqual(body, codex["developer_instructions"].strip())

    def test_check_reports_all_changes_without_repair(self):
        self.generate()
        config = self.first / ".codex/config.toml"
        role = self.first / ".claude/agents/reviewer.md"
        self.assertEqual(config.read_bytes(), b"cap = 3\n")
        config.write_bytes(b"cap = 99\n")
        role.unlink()
        log = self.generate("--check", success=False)
        self.assertIn("config.toml", log)
        self.assertIn("reviewer.md", log)
        self.assertEqual(config.read_bytes(), b"cap = 99\n")
        self.assertFalse(role.exists())
        self.generate()
        self.generate("--check")

    def test_missing_source_is_an_error_even_when_outputs_exist(self):
        self.generate()
        config = self.first / ".codex/config.toml"
        for name, missing in (("skills/implement.md", "implement.md"), ("files/CLAUDE.md.in", "CLAUDE.md.in"),
                              ("roles.toml", "developer")):
            with self.subTest(name=name):
                path = self.script.parent / name
                original = path.read_bytes()
                if name == "roles.toml":
                    path.write_bytes(original.replace(("[developer]\n" + self.role).encode(), b""))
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

    def test_read_only_destination_stays_intact_and_retry_works(self):
        guide = self.first / "AGENTS.md"
        original, mode = guide.read_bytes(), guide.stat().st_mode
        before = set(self.first.rglob("*"))
        guide.chmod(0o444)
        try:
            log = self.generate(success=False)
            self.assertEqual(guide.read_bytes(), original)
            self.assertEqual(set(self.first.rglob("*")), before)
            self.assertIn("read-only", log)
        finally:
            guide.chmod(mode)
        self.generate()
        self.generate("--check")

    def test_keyboard_interrupt_reports_projects_and_propagates(self):
        guide = self.first / "AGENTS.md"
        original = guide.read_bytes()
        before = set(self.first.rglob("*")), set(self.second.rglob("*"))
        args = [str(self.script), str(self.first), str(self.second)]
        errors = StringIO()
        with patch.object(Path, "replace", side_effect=KeyboardInterrupt), patch.object(sys, "argv", args), \
                redirect_stdout(StringIO()), redirect_stderr(errors), self.assertRaises(KeyboardInterrupt):
            runpy.run_path(str(self.script), run_name="__main__")
        self.assertEqual(guide.read_bytes(), original)
        self.assertEqual((set(self.first.rglob("*")), set(self.second.rglob("*"))), before)
        self.assertIn(f"Incomplete: {self.first.resolve()}", errors.getvalue())
        self.assertIn(f"Pending: {self.second.resolve()}", errors.getvalue())

    def test_interrupted_generation_preserves_complete_file_and_mode(self):
        guide = self.first / "AGENTS.md"
        guide.chmod(0o750)
        original, mode = guide.read_bytes(), guide.stat().st_mode
        before = set(self.first.rglob("*"))
        original_open = Path.open

        def interrupted(path, mode="r", *args, **kwargs):
            stream = original_open(path, mode, *args, **kwargs)
            if stream.writable():
                write = stream.write

                def fail(data):
                    write(data[:5])
                    raise OSError("simulated write failure")

                stream.write = fail
            return stream

        errors = StringIO()
        with patch.object(Path, "open", interrupted), patch.object(sys, "argv", [str(self.script)]), \
                redirect_stdout(StringIO()), redirect_stderr(errors), self.assertRaises(SystemExit) as result:
            runpy.run_path(str(self.script), run_name="__main__")
        self.assertNotEqual(result.exception.code, 0)
        self.assertIn("simulated write failure", errors.getvalue())
        self.assertEqual(guide.read_bytes(), original)
        self.assertEqual(set(self.first.rglob("*")), before)
        self.generate()
        self.assertEqual(guide.stat().st_mode, mode)
        self.generate("--check")

    def test_invalid_target_prevents_writes_to_both(self):
        for file, before, after, reason in (
                ("AGENTS.md", "shared-agents:end", "shared-agents:start", "shared-agents markers"),
                ("docs/agents/project.toml", '"second"', '"../outside"', "invalid or missing slug")):
            with self.subTest(file=file):
                path = self.second / file
                original = path.read_bytes()
                path.write_bytes(original.replace(before.encode(), after.encode()))
                self.assertIn(reason, self.generate(self.first, self.second, success=False))
                self.assertFalse((self.first / ".codex").exists())
                path.write_bytes(original)

    def test_static_template_cannot_overwrite_local_guide(self):
        guide = self.first / "AGENTS.md"
        original = guide.read_bytes()
        (self.script.parent / "files/AGENTS.md.in").write_bytes(b"Conflicting template.\n")
        self.assertIn("unexpected ['AGENTS.md.in']", self.generate(success=False))
        self.assertEqual(guide.read_bytes(), original)

    def test_static_templates_cannot_replace_project_files_or_user_overrides(self):
        for name in ("docs/agents/project.md", ".claude/settings.json", ".agents/plugins/first/plugin.json",
                     ".claude/settings.local.json", "CLAUDE.local.md"):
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
            if sys.platform == "win32":
                import _winapi
                _winapi.CreateJunction(str(self.second), str(self.first / ".codex"))
            else:
                (self.first / ".codex").symlink_to(self.second, target_is_directory=True)
        except OSError as error:
            self.skipTest(str(error))
        self.assertIn("Refusing redirected output", self.generate(success=False))
        self.assertFalse((self.second / "config.toml").exists())

    def test_refuse_hard_linked_output(self):
        other = self.second / "local.txt"
        other.write_bytes(b"Local settings.\n")
        (self.first / "CLAUDE.md").hardlink_to(other)
        self.assertIn("Refusing redirected output", self.generate(success=False))
        self.assertEqual(other.read_bytes(), b"Local settings.\n")
