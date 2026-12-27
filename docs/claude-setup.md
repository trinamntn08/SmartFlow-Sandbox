# Claude Code setup

Open the repository root and start a fresh session. [CLAUDE.md](../CLAUDE.md) imports [AGENTS.md](../AGENTS.md) and adds only client-specific guidance. See [Claude memory and imports](https://code.claude.com/docs/en/memory).

## Use the roles and skills

The [six project roles](../AGENTS.md#project-roles-and-skills) live in [.claude/agents/](../.claude/agents/). Use `/agents` to inspect them, then ask Claude to delegate by name with the baseline, owned paths, acceptance criteria and [checks](../AGENTS.md#checks). They inherit the session model. See [Claude subagents](https://code.claude.com/docs/en/sub-agents).

Both `/smartflow-sandbox-deliver-feature` and `/smartflow-sandbox-review-change` use `/smartflow-sandbox-tdd`. Assign a builder for each feature or bug fix and a separate read-only reviewer. If delegation is unavailable, use separate agent sessions. Use `/smartflow-sandbox-orchestrate` for shared acceptance tests and [exploratory testing](agents/workflow.md#exploratory-testing). Thin wrappers in [.claude/skills/](../.claude/skills/) load the shared workflows in [.agents/skills/](../.agents/skills/). Regenerate both from the [shared source](agents/workflow.md#maintain-this-setup). See [Claude skills](https://code.claude.com/docs/en/skills).

## Settings and verification

[.claude/settings.json](../.claude/settings.json) lists specific local checks and Git commands for roles with Bash access. The [generated tester and reviewer roles](agents/workflow.md#read-only-assignments) allow only `Read`, `Glob` and `Grep`. Supply the diff and test evidence directly. The primary agent runs any commands needed to provide further evidence. See [Claude subagent tools](https://code.claude.com/docs/en/sub-agents#restrict-which-tools-a-subagent-can-use).

Claude's file tools exclude `.env`, PEM and key files, and files inside directories named `secrets`. Shell access uses the session permissions. [Claude file permissions](https://code.claude.com/docs/en/permissions#read-and-edit)

README build commands use PowerShell. Translate quoting, paths and environment assignments if using Git Bash. Personal overrides belong in ignored `CLAUDE.local.md` or `.claude/settings.local.json`.

Run the [setup checks](agents/workflow.md#maintain-this-setup). In a fresh Claude session, use `/memory`, `/agents` and the skill menu to verify imported guidance, six roles and four skills.

[Adaptation source](provenance.md)
