# Shared agent configuration

SmartFlow-Sandbox hosts the source for this project and [SmartSmash](https://github.com/trinamntn08/SmartSmash). Both repositories commit the rendered files so clients can discover their configuration without running the generator.

## What to edit

| Change | Edit |
| --- | --- |
| A role description or behavior shared by all clients | [roles.toml](roles.toml) |
| Role assignments and common rules in the root instructions | [roles.md](roles.md) |
| Skill text or metadata | [skills/](skills/) |
| Client tool lists and output formats | [generate.py](generate.py) |
| Shared workflow, handoff template, client imports or Codex settings | The corresponding `.in` template under [files/](files/) |
| Checker, read-only launcher, Claude command guard or their tests | The script in [tools/](../). Other projects receive an exact copy |
| Local build, testing, paths, compatibility or Git rules | Each repository’s `AGENTS.md` outside the marked section and `docs/agents/project.md` |
| Local names, heading anchors, ignored local paths and mandatory credential exclusions | Each repository’s `docs/agents/project.toml` |
| Client permissions and plugin metadata | Each repository’s `.claude/settings.json` and Antigravity `plugin.json` |

The renderer substitutes `{{project}}`, `{{slug}}`, `{{checks}}` and `{{git}}` from the target profile. Role descriptions and instructions come from one entry per role. Client tool lists are derived automatically. Each skill is written in full to `.agents/skills/` and to `.claude/skills/`, where Claude looks for it. Only the text between the two shared-agents markers in the root instructions is generated. Changes to ordinary project notes require no generation.

## Update this checkout

Edit [roles.toml](roles.toml) once for all three clients. Run these commands at the repository root with Python 3.11+.

```sh
python tools/agent_config/generate.py
python tools/agent_config/generate.py --check
python tools/check_agents.py
python -B -m unittest discover -s tools -p 'test_*.py'
git diff --check
```

Only the builders and test author receive editing tools. The checker independently verifies the restricted tool lists and the hook that limits Bash for Claude's read-only roles. The Codex profiles for testers and reviewers live outside the native subagent directory. Use the [read-only launcher](../../docs/codex-setup.md#read-only-roles) with a signed-in CLI. See the [assignment procedure](../../docs/agents/workflow.md#read-only-assignments) for all clients.

When migrating a target with the previous layout, inspect the three tracked files for `graph-tester`, `workspace-tester` and `change-reviewer` in `.codex/agents/`. Preserve local edits and move those profiles to `.codex/read-only/` before regeneration. Both modes reject unexpected role files to prevent a writable duplicate from remaining discoverable. Gemini CLI is no longer generated. When updating an older target, remove its `.gemini/agents/`, rename `docs/gemini-setup.md` to `docs/antigravity-setup.md` and update links to it. After renaming an Antigravity plugin, check the old directory for duplicate roles. The generator never removes files.

## Update both repositories

Run from the root of a reviewed SmartFlow-Sandbox checkout with Python 3.11+. Start with clean generated files in each target and replace the example path with the actual SmartSmash checkout.

```sh
python tools/agent_config/generate.py . ../SmartSmash
python tools/agent_config/generate.py --check . ../SmartSmash
```

With no target the generator updates SmartFlow-Sandbox only. The first command rewrites changed outputs and lists their paths. It never deletes obsolete files. Review any role or skill removals separately. The second command reports drift without writing. Run these checks from each repository root.

```sh
python tools/check_agents.py
python -B -m unittest discover -s tools -p 'test_*.py'
git diff --check
```

Review the changes and publish SmartFlow-Sandbox first. In SmartSmash, set the `ref` for **Fetch the shared agent generator** in `.github/workflows/source-checks.yml` to the full reviewed SmartFlow-Sandbox commit SHA. Commit the generated changes with that pin. The SmartSmash CI job checks against that revision, so future edits to the source cannot silently change an existing release.

To reproduce an older SmartSmash version, check out its pinned source revision in a separate directory and run that revision’s `generate.py --check` with the SmartSmash checkout as the sole target. The generator does not fetch, stage, commit or push.
