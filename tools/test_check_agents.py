"""Test disposable configurations. Maintained in SmartFlow-Sandbox/tools."""

import io
from pathlib import Path
import shutil
import subprocess
import tempfile
import tomllib
import unittest
from unittest.mock import patch

import check_agents
from check_agents import SLUG


class AgentChecks(unittest.TestCase):
    def setUp(self):
        self.root = Path(self.enterContext(tempfile.TemporaryDirectory()))
        for pattern in ("docs/agents/project.md", "docs/agents/project.toml",
                        "AGENTS.md", "CLAUDE.md", ".codex/config.toml",
                        ".claude/settings.json", ".agents/plugins/*/plugin.json",
                        ".codex/agents/*.toml", ".codex/read-only/*.toml", ".agents/plugins/*/agents/*.md",
                        ".claude/agents/*.md",
                        ".agents/skills/*/SKILL.md", ".claude/skills/*/SKILL.md"):
            for source in check_agents.ROOT.glob(pattern):
                copy = self.root / source.relative_to(check_agents.ROOT)
                copy.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(source, copy)
        self.enterContext(patch.object(check_agents, "ROOT", self.root))

    def replace(self, filename, before, after):
        path = self.root / filename
        text = path.read_text(encoding="utf-8")
        self.assertIn(before, text)
        path.write_text(text.replace(before, after), encoding="utf-8")

    def swap_destinations(self, first, second):
        self.replace("AGENTS.md", first, "placeholder")
        self.replace("AGENTS.md", second, first)
        self.replace("AGENTS.md", "placeholder", second)

    def move_to_example(self, filename, reference, replacement):
        self.replace(filename, reference, replacement)
        with (self.root / filename).open("a", encoding="utf-8") as file:
            file.write(f"\n```markdown\n{reference}\n```\n")

    def test_shared_setup(self):
        check_agents.check_config()
        check_agents.check_roles()
        check_agents.check_skills()

    def test_credential_protection(self):
        settings = self.root / ".claude/settings.json"
        original = settings.read_text(encoding="utf-8")
        profile = self.root / "docs/agents/project.toml"
        for rule in tomllib.loads(profile.read_text(encoding="utf-8"))["required_read_denials"]:
            with self.subTest(rule=rule):
                settings.write_text(original.replace(rule, "Read(unrelated)"), encoding="utf-8")
                with self.assertRaisesRegex(ValueError, "Claude settings"):
                    check_agents.check_config()

    def test_shared_settings_cannot_disable_the_command_guard(self):
        self.replace(".claude/settings.json", '"permissions"', '"disableAllHooks": true, "permissions"')
        with self.assertRaisesRegex(ValueError, "disableAllHooks"):
            check_agents.check_config()

    def test_missing_project_instructions(self):
        self.replace("docs/agents/project.md", "## graph-tester", "## other")
        with self.assertRaisesRegex(ValueError, "graph-tester"):
            check_agents.check_config()

    def test_unknown_project_anchor(self):
        self.replace("docs/agents/project.toml", 'checks = "', 'checks = "absent-')
        with self.assertRaisesRegex(ValueError, "anchor"):
            check_agents.check_config()

    def test_links_skip_private_files_and_other_worktrees(self):
        with tempfile.TemporaryDirectory() as folder, patch.object(check_agents, "ROOT", Path(folder).resolve()):
            profile = Path(folder) / "docs/agents/project.toml"
            profile.parent.mkdir(parents=True)
            profile.write_text('local_paths = ["CLAUDE.local.md", "docs/private/"]', encoding="utf-8")
            for name in ("CLAUDE.local.md", ".claude/worktrees/other/README.md", "docs/private/notes.md"):
                path = Path(folder) / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("[local](missing.md)", encoding="utf-8")
            guide = Path(folder) / "AGENTS.md"
            guide.write_text("[guide](AGENTS.md)", encoding="utf-8")
            self.assertEqual(check_agents.check_links(), 1)
            guide.write_text("[guide](missing.md)", encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "missing link target"):
                check_agents.check_links()

    def test_links_skip_untracked_notes(self):
        with tempfile.TemporaryDirectory() as folder, patch.object(check_agents, "ROOT", Path(folder).resolve()):
            def git(*args):
                subprocess.run(["git", "-C", folder, *args], check=True, capture_output=True)

            profile = Path(folder) / "docs/agents/project.toml"
            profile.parent.mkdir(parents=True)
            profile.write_text("local_paths = []", encoding="utf-8")
            (Path(folder) / "AGENTS.md").write_text("[guide](AGENTS.md)", encoding="utf-8")
            for name in ("draft.md", "docs/agents/draft caf\u00e9.md"):
                with self.subTest(name=name):
                    note = Path(folder) / name
                    note.write_text("[old](missing.md)", encoding="utf-8")
                    # Without Git there is no way to tell notes apart, so check everything.
                    with self.assertRaisesRegex(ValueError, "missing link target"):
                        check_agents.check_links()
                    git("init")
                    git("add", "AGENTS.md")
                    self.assertEqual(check_agents.check_links(), 1)
                    git("add", name)
                    with self.assertRaisesRegex(ValueError, "missing link target"):
                        check_agents.check_links()
                    note.unlink()
                    (Path(folder) / ".git").rename(Path(folder) / f"old-{note.stem}")

    def test_setup_note_paths_checked_only_after_staging(self):
        # Keep both document checks active without copying the sources the real guides refer to.
        for check in ("check_config", "check_roles", "check_skills"):
            self.enterContext(patch.object(check_agents, check))
        subprocess.run(["git", "init", "-q", self.root], check=True)
        name = "docs/draft-setup.md"
        note = self.root / name
        note.write_text("See `missing.py`.", encoding="utf-8")
        read = check_agents.markdown_without_examples
        self.enterContext(patch.object(check_agents, "markdown_without_examples",
                                       side_effect=lambda path: read(path) if path == note else ""))
        with patch("sys.stdout", new_callable=io.StringIO) as output, \
                patch("sys.stderr", new_callable=io.StringIO) as errors:
            self.assertEqual(check_agents.main(), 0, errors.getvalue())
            self.assertIn(name, output.getvalue())
            subprocess.run(["git", "-C", self.root, "add", name], check=True)
            self.assertEqual(check_agents.main(), 1)
            self.assertIn("missing instruction path: missing.py", errors.getvalue())

    def test_missing_role(self):
        (self.root / ".codex/agents/tdd-engineer.toml").unlink()
        with self.assertRaisesRegex(ValueError, "Codex.*tdd-engineer"):
            check_agents.check_roles()

    def test_swapped_role_destinations(self):
        self.swap_destinations("ui-builder.toml", "domain-builder.toml")
        with self.assertRaisesRegex(ValueError, "AGENTS.md.*builder"):
            check_agents.check_roles()

    def test_swapped_skill_destinations(self):
        self.swap_destinations(f"{SLUG}-review-change/SKILL.md",
                               f"{SLUG}-deliver-feature/SKILL.md")
        with self.assertRaisesRegex(ValueError, "AGENTS.md.*(review-change|deliver-feature)"):
            check_agents.check_skills()

    def test_claude_skill_differs_from_shared_skill(self):
        for name in sorted(check_agents.SKILLS):
            path = self.root / f".claude/skills/{name}/SKILL.md"
            target = f".agents/skills/{name}/SKILL.md"
            shared = (self.root / target).read_text(encoding="utf-8")
            header = shared.partition("\n---\n")[0]
            for label, changed in (
                    ("extra text", shared + "\nLocal drift.\n"),
                    ("other description", shared.replace('description: "', 'description: "Local. ', 1)),
                    ("link instead of the text", f"{header}\n---\n\nFollow [{target}](../../../{target}).\n")):
                with self.subTest(name=name, change=label):
                    path.write_text(changed, encoding="utf-8")
                    with self.assertRaisesRegex(ValueError, f"claude.*{name}.*differs"):
                        check_agents.check_skills()
            path.write_text(shared, encoding="utf-8")

    def test_orchestration_missing_role(self):
        self.replace(f".agents/skills/{SLUG}-orchestrate/SKILL.md",
                     "`workspace-tester`", "`viewport-tester`")
        with self.assertRaisesRegex(ValueError, "orchestrate.*workspace-tester"):
            check_agents.check_skills()

    def test_orchestration_missing_tdd_link(self):
        self.replace(f".agents/skills/{SLUG}-orchestrate/SKILL.md",
                     f"[TDD](../{SLUG}-tdd/SKILL.md)", f"(../{SLUG}-tdd/SKILL.md)")
        with self.assertRaisesRegex(ValueError, "orchestrate.*TDD"):
            check_agents.check_skills()

    def test_role_only_in_example(self):
        self.move_to_example(f".agents/skills/{SLUG}-orchestrate/SKILL.md",
                             "`workspace-tester`", "`viewport-tester`")
        with self.assertRaisesRegex(ValueError, "orchestrate.*workspace-tester"):
            check_agents.check_skills()

    def test_tdd_link_only_in_example(self):
        self.move_to_example(f".agents/skills/{SLUG}-orchestrate/SKILL.md",
                             f"[TDD](../{SLUG}-tdd/SKILL.md)",
                             f"[TDD](../{SLUG}-deliver-feature/SKILL.md)")
        with self.assertRaisesRegex(ValueError, "orchestrate.*TDD"):
            check_agents.check_skills()

    def test_instructions_differ(self):
        with (self.root / ".claude/agents/ui-builder.md").open("a", encoding="utf-8") as file:
            file.write("\nLocal instruction drift.\n")
        with self.assertRaisesRegex(ValueError, "ui-builder.md.*instructions"):
            check_agents.check_roles()

    def test_codex_permissions_override(self):
        with (self.root / ".codex/read-only/change-reviewer.toml").open("a", encoding="utf-8") as file:
            file.write('\nsandbox_mode = "workspace-write"\n')
        with self.assertRaisesRegex(ValueError, "change-reviewer.toml"):
            check_agents.check_roles()

    def test_codex_wrong_instruction_type(self):
        path = self.root / ".codex/agents/ui-builder.toml"
        header = path.read_text(encoding="utf-8").split("developer_instructions =")[0]
        path.write_text(header + "developer_instructions = 7\n", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "ui-builder.toml.*developer_instructions"):
            check_agents.check_roles()

    def test_codex_readers_are_separate(self):
        for name in check_agents.READ_ONLY_ROLES:
            with self.subTest(role=name):
                self.assertFalse((self.root / f".codex/agents/{name}.toml").exists())
                self.assertTrue((self.root / f".codex/read-only/{name}.toml").is_file())

    def test_codex_duplicate_reader(self):
        for name in check_agents.READ_ONLY_ROLES:
            with self.subTest(role=name):
                alias = self.root / f".codex/agents/{name}.toml"
                shutil.copyfile(self.root / f".codex/read-only/{name}.toml", alias)
                with self.assertRaisesRegex(ValueError, f"Codex.*{name}"):
                    check_agents.check_roles()
                alias.unlink()

    def test_nested_alias(self):
        for folder in (Path(".codex/agents"), *check_agents.CLIENTS.values()):
            with self.subTest(folder=folder):
                source = next((self.root / folder).glob("ui-builder.*"))
                alias = source.parent / "other" / source.name
                alias.parent.mkdir()
                shutil.copyfile(source, alias)
                with self.assertRaisesRegex(ValueError, "other/ui-builder"):
                    check_agents.check_roles()
                alias.unlink()

    def test_previous_plugin_cannot_register_a_second_reader(self):
        plugin = self.root / ".agents/plugins/previous"
        agents = plugin / "agents"
        agents.mkdir(parents=True)
        (plugin / "plugin.json").write_text('{"name":"previous","version":"0.1.0"}', encoding="utf-8")
        definition = ('---\nname: "change-reviewer"\ndescription: "Review"\n'
                      'subagent: true\ntools: ["read_file","run_command"]\n---\n\nReview.\n')
        (agents / "other.md").write_text(definition.replace("change-reviewer", "other"), encoding="utf-8")
        check_agents.check_roles()
        for filename in ("change-reviewer.md", "renamed.md"):
            with self.subTest(filename=filename):
                old = agents / filename
                old.write_text(definition, encoding="utf-8")
                with self.assertRaisesRegex(ValueError, "previous.*" + filename):
                    check_agents.check_roles()
                old.unlink()

    def test_claude_readers_cannot_edit(self):
        for name in check_agents.READ_ONLY_ROLES:
            with self.subTest(name=name):
                self.replace(f".claude/agents/{name}.md", "Read, Glob", "Read, Edit, Glob")
                with self.assertRaisesRegex(ValueError, f"{name}.md.*tools"):
                    check_agents.check_roles()
                self.replace(f".claude/agents/{name}.md", "Read, Edit, Glob", "Read, Glob")

    def test_claude_readers_require_the_command_guard(self):
        for name in check_agents.READ_ONLY_ROLES:
            path = self.root / f".claude/agents/{name}.md"
            original = path.read_text(encoding="utf-8")
            unguarded = "".join(line for line in original.splitlines(keepends=True) if not line.startswith("hooks:"))
            for label, changed in (("no hook", unguarded),
                                   ("ignored failure", original.replace(" || exit 2", "")),
                                   ("wrong event", original.replace("PreToolUse", "PostToolUse")),
                                   ("wrong script", original.replace("review_git.py", "other.py"))):
                with self.subTest(name=name, change=label):
                    self.assertNotEqual(changed, original)
                    path.write_text(changed, encoding="utf-8")
                    with self.assertRaisesRegex(ValueError, f"{name}.md.*guard"):
                        check_agents.check_roles()
            path.write_text(original, encoding="utf-8")

    def test_no_extra_reader_metadata(self):
        for directory in check_agents.CLIENTS.values():
            path = directory / "change-reviewer.md"
            original = (self.root / path).read_bytes()
            with self.subTest(directory=directory):
                self.replace(path, "tools:", 'mcpServers: ["extra"]\ntools:')
                with self.assertRaisesRegex(ValueError, "change-reviewer.md.*metadata"):
                    check_agents.check_roles()
            (self.root / path).write_bytes(original)

    def test_no_implicit_antigravity_tools(self):
        self.replace(f".agents/plugins/{SLUG}/agents/graph-tester.md",
                     "excludeDefaultComponents: true", "excludeDefaultComponents: false")
        with self.assertRaisesRegex(ValueError, "graph-tester.md.*default"):
            check_agents.check_roles()

    def test_graph_tester_rejects_write_tool(self):
        self.replace(f".agents/plugins/{SLUG}/agents/graph-tester.md", '"read_file"', '"read_file","write_file"')
        with self.assertRaisesRegex(ValueError, "graph-tester.md.*tools"):
            check_agents.check_roles()

    def test_workspace_tester_rejects_edit_tool(self):
        self.replace(f".agents/plugins/{SLUG}/agents/workspace-tester.md",
                     '"read_file"', '"read_file","edit_file"')
        with self.assertRaisesRegex(ValueError, "workspace-tester.md.*tools"):
            check_agents.check_roles()


if __name__ == "__main__":
    unittest.main()
