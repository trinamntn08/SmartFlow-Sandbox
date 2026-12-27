"""Test disposable configurations. Generated from SmartFlow-Sandbox/tools/agent_config."""

from pathlib import Path
import shutil
import tempfile
import tomllib
import unittest
from unittest.mock import patch

import check_agents


class AgentChecks(unittest.TestCase):
    def setUp(self):
        self.root = Path(self.enterContext(tempfile.TemporaryDirectory()))
        for pattern in ("docs/agents/project.md", "docs/agents/project.toml",
                        "AGENTS.md", "CLAUDE.md", "GEMINI.md", ".codex/config.toml",
                        ".claude/settings.json", ".agents/plugins/*/plugin.json",
                        ".codex/agents/*.toml", ".codex/read-only/*.toml", ".agents/plugins/*/agents/*.md",
                        ".gemini/agents/*.md", ".claude/agents/*.md",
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

    def test_missing_role(self):
        (self.root / ".codex/agents/tdd-engineer.toml").unlink()
        with self.assertRaisesRegex(ValueError, "Codex.*tdd-engineer"):
            check_agents.check_roles()

    def test_swapped_role_destinations(self):
        self.swap_destinations("ui-builder.toml", "domain-builder.toml")
        with self.assertRaisesRegex(ValueError, "AGENTS.md.*builder"):
            check_agents.check_roles()

    def test_swapped_skill_destinations(self):
        self.swap_destinations("smartflow-sandbox-review-change/SKILL.md",
                               "smartflow-sandbox-deliver-feature/SKILL.md")
        with self.assertRaisesRegex(ValueError, "AGENTS.md.*(review-change|deliver-feature)"):
            check_agents.check_skills()

    def test_wrong_wrapper_destination(self):
        self.replace(".claude/skills/smartflow-sandbox-tdd/SKILL.md",
                     "(../../../.agents/skills/smartflow-sandbox-tdd/SKILL.md)",
                     "(../../../.agents/skills/smartflow-sandbox-deliver-feature/SKILL.md) "
                     "See ../../../.agents/skills/smartflow-sandbox-tdd/SKILL.md")
        with self.assertRaisesRegex(ValueError, "smartflow-sandbox-tdd.*reference"):
            check_agents.check_skills()

    def test_orchestration_missing_role(self):
        self.replace(".agents/skills/smartflow-sandbox-orchestrate/SKILL.md",
                     "`workspace-tester`", "`viewport-tester`")
        with self.assertRaisesRegex(ValueError, "orchestrate.*workspace-tester"):
            check_agents.check_skills()

    def test_orchestration_missing_tdd_link(self):
        self.replace(".agents/skills/smartflow-sandbox-orchestrate/SKILL.md",
                     "[TDD](../smartflow-sandbox-tdd/SKILL.md)", "(../smartflow-sandbox-tdd/SKILL.md)")
        with self.assertRaisesRegex(ValueError, "orchestrate.*TDD"):
            check_agents.check_skills()

    def test_role_only_in_example(self):
        self.move_to_example(".agents/skills/smartflow-sandbox-orchestrate/SKILL.md",
                             "`workspace-tester`", "`viewport-tester`")
        with self.assertRaisesRegex(ValueError, "orchestrate.*workspace-tester"):
            check_agents.check_skills()

    def test_tdd_link_only_in_example(self):
        self.move_to_example(".agents/skills/smartflow-sandbox-orchestrate/SKILL.md",
                             "[TDD](../smartflow-sandbox-tdd/SKILL.md)",
                             "[TDD](../smartflow-sandbox-deliver-feature/SKILL.md)")
        with self.assertRaisesRegex(ValueError, "orchestrate.*TDD"):
            check_agents.check_skills()

    def test_wrapper_link_only_in_example(self):
        target = ".agents/skills/smartflow-sandbox-tdd/SKILL.md"
        self.move_to_example(".claude/skills/smartflow-sandbox-tdd/SKILL.md",
                             f"[{target}](../../../{target})", "TDD")
        with self.assertRaisesRegex(ValueError, "smartflow-sandbox-tdd.*reference"):
            check_agents.check_skills()

    def test_instructions_differ(self):
        with (self.root / ".gemini/agents/ui-builder.md").open("a", encoding="utf-8") as file:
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

    def test_reviewer_extra_tool(self):
        self.replace(".claude/agents/change-reviewer.md", "Grep", "Grep, Bash")
        with self.assertRaisesRegex(ValueError, "change-reviewer.md.*tools"):
            check_agents.check_roles()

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
        self.replace(".agents/plugins/smartflow-sandbox/agents/graph-tester.md",
                     "excludeDefaultComponents: true", "excludeDefaultComponents: false")
        with self.assertRaisesRegex(ValueError, "graph-tester.md.*default"):
            check_agents.check_roles()

    def test_graph_tester_rejects_write_tool(self):
        self.replace(".gemini/agents/graph-tester.md", '"read_file"', '"read_file","write_file"')
        with self.assertRaisesRegex(ValueError, "graph-tester.md.*tools"):
            check_agents.check_roles()

    def test_workspace_tester_rejects_edit_tool(self):
        self.replace(".agents/plugins/smartflow-sandbox/agents/workspace-tester.md",
                     '"read_file"', '"read_file","edit_file"')
        with self.assertRaisesRegex(ValueError, "workspace-tester.md.*tools"):
            check_agents.check_roles()


if __name__ == "__main__":
    unittest.main()
