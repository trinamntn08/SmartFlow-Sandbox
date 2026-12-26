# Claude Code setup

Open the repository root and start a fresh session. [CLAUDE.md](../CLAUDE.md) imports [AGENTS.md](../AGENTS.md) and adds only client-specific guidance. See [Claude memory and imports](https://code.claude.com/docs/en/memory).

## Use the roles and skills

The three roles live in [.claude/agents/](../.claude/agents/): `ui-builder`, `domain-builder` and `change-reviewer`. Use `/agents` to inspect them, then ask Claude to delegate by name with the baseline, owned paths, acceptance criteria and [checks](../AGENTS.md#checks). They inherit the session model. See [Claude subagents](https://code.claude.com/docs/en/sub-agents).

Both `/smartflow-sandbox-deliver-feature` and `/smartflow-sandbox-review-change` use `/smartflow-sandbox-tdd`. Assign a builder for each feature or bug fix and a separate read-only reviewer. If delegation is unavailable, use separate agent sessions. Thin wrappers in [.claude/skills/](../.claude/skills/) load the shared workflows in [.agents/skills/](../.agents/skills/). Update shared instructions there and keep wrapper metadata in sync. See [Claude skills](https://code.claude.com/docs/en/skills).

## Settings and verification

[.claude/settings.json](../.claude/settings.json) lists specific local checks and read-only Git commands for the Bash tool. Review these settings when trusting the workspace. Other commands use normal session permissions. Read-only reviewer behavior is an instruction; Bash access can still modify files. See [Claude settings](https://code.claude.com/docs/en/settings).

Claude's file tools exclude `.env`, PEM and key files, and files inside directories named `secrets`. Shell access uses the session permissions. [Claude file permissions](https://code.claude.com/docs/en/permissions#read-and-edit)

README build commands use PowerShell. Translate quoting, paths and environment assignments if using Git Bash. Personal overrides belong in ignored `CLAUDE.local.md` or `.claude/settings.local.json`.

Run `python tools/check_agents.py` (Python 3.11+) and `git diff --check`. In a fresh Claude session, use `/memory`, `/agents` and the skill menu to verify imported guidance, all three roles and all three skills.

Claude Code was not available on PATH during integration on December 4, 2026. Runtime discovery remains unverified. [Adaptation source](provenance.md)
