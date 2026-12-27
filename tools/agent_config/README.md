# Shared agent configuration

SmartFlow-Sandbox hosts the source for this project and [SmartSmash](https://github.com/trinamntn08/SmartSmash). Both repositories commit the rendered files so a client can start in a clean checkout without Python, network access or a second checkout.

## What to edit

| Change | Edit |
| --- | --- |
| A role description or behavior shared by all clients | [roles.toml](roles.toml) |
| Role assignments and common rules in the root instructions | [roles.md](roles.md) |
| Skill text or metadata | [skills/](skills/) |
| Client tool lists and output formats | [generate.py](generate.py) |
| Shared workflow, handoff template, client imports, Codex settings or checker | The corresponding `.in` template under [files/](files/) |
| Local build, testing, paths, compatibility or Git rules | Each repository’s `AGENTS.md` outside the marked section and `docs/agents/project.md` |
| Local names, heading anchors, ignored local paths and mandatory credential exclusions | Each repository’s `docs/agents/project.toml` |
| Client permissions and plugin metadata | Each repository’s `.claude/settings.json` and Antigravity `plugin.json` |

The renderer substitutes `{{project}}`, `{{slug}}`, `{{checks}}` and `{{git}}` from the target profile. Role descriptions and instructions come from one entry per role. Client tool lists and Claude skill wrappers are derived automatically. Only the text between the two shared-agents markers in the root instructions is generated. Changes to ordinary project notes require no generation.

## Update both repositories

Run from the root of a reviewed SmartFlow-Sandbox checkout with Python 3.11+. Start with clean generated files in each target and replace the example path with the actual SmartSmash checkout.

```sh
python tools/agent_config/generate.py . ../SmartSmash
python tools/agent_config/generate.py --check . ../SmartSmash
python -B -m unittest discover -s tools -p 'test_generate_agents.py'
```

With no target the generator updates SmartFlow-Sandbox only. The first command rewrites changed outputs and lists their paths. It never deletes obsolete files. Review any role or skill removals separately. The second command reports drift without writing. Run these checks from each repository root.

```sh
python tools/check_agents.py
python -B -m unittest discover -s tools -p 'test_check_agents.py'
git diff --check
```

Review the changes and publish SmartFlow-Sandbox first. In SmartSmash, set the `ref` for **Fetch the shared agent generator** in `.github/workflows/source-checks.yml` to the full reviewed SmartFlow-Sandbox commit SHA. Commit the generated changes with that pin. The SmartSmash CI job checks against that revision, so future edits to the source cannot silently change an existing release.

To reproduce an older SmartSmash version, check out its pinned source revision in a separate directory and run that revision’s `generate.py --check` with the SmartSmash checkout as the sole target. The generator does not fetch, stage, commit or push.
