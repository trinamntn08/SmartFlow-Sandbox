# Codex / GPT setup

Open this repository root as the project and start a fresh session. [AGENTS.md](../AGENTS.md) supplies shared rules. Trusted projects can load [.codex/config.toml](../.codex/config.toml); it caps spawned agent threads at three, excluding the primary agent. Each role inherits the active session model and permissions. This setup applies to supported GPT models without maintaining model-specific copies. See the official [subagent configuration](https://learn.chatgpt.com/docs/agent-configuration/subagents).

## Use the roles and skills

Project roles are standalone TOML files in [.codex/agents/](../.codex/agents/): `ui-builder`, `domain-builder`, and `change-reviewer`. Assign a role the baseline, owned paths, acceptance criteria and checks from [AGENTS.md](../AGENTS.md#project-roles-and-skills). If the client has no role selector, give its delegation tool the matching role instructions explicitly; if delegation is unavailable, follow them in the primary session.

Shared skills live in [.agents/skills/](../.agents/skills/). Invoke `$smartflow-sandbox-deliver-feature` or `$smartflow-sandbox-review-change`, or select the workflow through the client's skill picker. Discovery depends on client support; see [Codex skills](https://learn.chatgpt.com/docs/build-skills).

Example: "Use `$smartflow-sandbox-deliver-feature` to implement the agreed native workspace widget change. Assign the interface work to `ui-builder` and verify the Qt journey."

## Verify the setup

Run `python tools/check_agents.py` with Python 3.11+ and `git diff --check`. In a fresh trusted session, confirm the root instructions, all three roles and both skills are available. Project configuration may require workspace trust in your client. The static checker does not verify runtime discovery.

This integration was statically checked on December 4, 2026; no fresh Codex discovery session was launched. [Adaptation source](provenance.md)
