# Codex / GPT setup

Open this repository root as the project and start a fresh session. [AGENTS.md](../AGENTS.md) supplies shared rules. Trusted projects can load [.codex/config.toml](../.codex/config.toml); it caps spawned agent threads at three, excluding the primary agent. Each role inherits the active session model and permissions. This setup applies to supported GPT models without maintaining model-specific copies. See the official [subagent configuration](https://learn.chatgpt.com/docs/agent-configuration/subagents).

## Use the roles and skills

Project roles are standalone TOML files in [.codex/agents/](../.codex/agents/). Assign each feature or fix to `ui-builder` or `domain-builder` as appropriate and give a separate `change-reviewer` the integrated diff and test evidence. Supply the baseline, owned paths, acceptance criteria and [checks](../AGENTS.md#checks). If the client has no role selector, give its delegation tool the matching instructions explicitly. If delegation is unavailable, use separate agent sessions.

Shared skills live in [.agents/skills/](../.agents/skills/). Both `$smartflow-sandbox-deliver-feature` and `$smartflow-sandbox-review-change` use `$smartflow-sandbox-tdd`. You can also select the workflow through the client's skill picker. See [Codex skills](https://learn.chatgpt.com/docs/build-skills).

For example, “Use `$smartflow-sandbox-deliver-feature` for the workspace fix. Have `ui-builder` reproduce the bug with a failing test, fix it and verify the Qt journey. Assign a different `change-reviewer` to check the final diff and test results.”

## Verify the setup

Run `python tools/check_agents.py` with Python 3.11+ and `git diff --check`. In a fresh trusted session, confirm the root instructions, all three roles and all three skills are available. Project configuration may require workspace trust in your client. The static checker does not verify runtime discovery.

[Adaptation source](provenance.md)
