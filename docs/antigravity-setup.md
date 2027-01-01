# Antigravity setup

## Get started

Read the [local role instructions](agents/project.md) and [repository map](../AGENTS.md#repository-map).

- Open the repository root in a fresh session. Trust the workspace to load the [plugin](../.agents/plugins/smartflow-sandbox/plugin.json).
- Check [shared rules](../AGENTS.md) and [Antigravity instructions](../GEMINI.md).

## Use the skills

- Implement a feature or fix with a failing test first using `smartflow-sandbox-implement`.
- Investigate uncertain behavior using `smartflow-sandbox-test`.
- Request independent review using `smartflow-sandbox-review`.
- Coordinate parallel work or handoffs using `smartflow-sandbox-orchestrate`.
- Ask for a visual explanation of a module, architecture or code flow. Select `smartflow-sandbox-explain` explicitly when needed.

## Read-only roles

- Assign `tester` or `reviewer` by name.
- They can read, search and report findings. They have no shell or editor.
- Give the reviewer [one complete brief](agents/workflow.md#read-only-assignments) and a diff file covering all changes, including new files.

## Verify the setup

- Run the [configuration checks](../AGENTS.md#checks). Confirm [three roles](../.agents/plugins/smartflow-sandbox/agents/) and [five skills](../.agents/skills/).
- **Optional CLI check** — Run `agy plugin validate .agents/plugins/smartflow-sandbox`, then `agy agents`.
- **Search check** — Ask `reviewer` to locate a known function. If it fails, check [tool names](../.agents/plugins/smartflow-sandbox/agents/reviewer.md) even if validation passed.

## See time and token use

- Use Antigravity's per-agent figures. Mark missing values unavailable. The local usage script only supports Codex and Claude Code.

[Shared workflow](agents/workflow.md) · [Task reports](agents/workflow.md#report-task-usage) · [Adaptation source](provenance.md)
