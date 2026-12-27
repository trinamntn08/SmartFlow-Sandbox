# Codex / GPT setup

Open this repository root as the project and start a fresh session. [AGENTS.md](../AGENTS.md) supplies shared rules. Trusted projects can load [.codex/config.toml](../.codex/config.toml); it caps spawned agent threads at three, excluding the primary agent. Each role inherits the active session model and permissions. This setup applies to supported GPT models without maintaining model-specific copies. See the official [subagent configuration](https://learn.chatgpt.com/docs/agent-configuration/subagents).

## Use the roles and skills

Project roles are standalone TOML files in [.codex/agents/](../.codex/agents/). Assign each feature or fix to `ui-builder` or `domain-builder` as appropriate and give a separate `change-reviewer` the integrated diff and test evidence. Supply the baseline, owned paths, acceptance criteria and [checks](../AGENTS.md#checks). If the client has no role selector, give its delegation tool the matching instructions explicitly. If delegation is unavailable, use separate agent sessions.

Shared skills live in [.agents/skills/](../.agents/skills/). Both `$smartflow-sandbox-deliver-feature` and `$smartflow-sandbox-review-change` use `$smartflow-sandbox-tdd`. Use `$smartflow-sandbox-orchestrate` for dependent work. Assign shared cases to `tdd-engineer` when needed. After integration, give `graph-tester` and `workspace-tester` [separate journeys](agents/workflow.md#exploratory-testing) on the same build. Schedule these assignments in stages within the thread limit. See [Codex skills](https://learn.chatgpt.com/docs/build-skills).

For example, “Use `$smartflow-sandbox-deliver-feature` for the workspace fix. Have `ui-builder` reproduce the bug with a failing test, fix it and verify the Qt journey. Assign a different `change-reviewer` to check the final diff and test results.”

## Verify the setup

Run the [setup checks](agents/workflow.md#maintain-this-setup). In a fresh trusted session, confirm the root instructions, six roles and four skills are available. For a live check, ask the coordinator to delegate to both testers and return each tester's proposed checks without editing files or launching the app. Read-only roles inherit session permissions. Choose a restricted session if you need enforced isolation.

[Adaptation source](provenance.md)
