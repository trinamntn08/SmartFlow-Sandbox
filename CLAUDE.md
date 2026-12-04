@AGENTS.md

## Claude Code

Use the shared repository rules above. Roles live in `.claude/agents/`; assign them by name with the Agent tool. Project skills are `/smartflow-sandbox-deliver-feature` and `/smartflow-sandbox-review-change`, wrapping `.agents/skills/`.

Build examples use PowerShell. When using Bash, translate paths and environment syntax for that shell. See [Claude setup](docs/claude-setup.md). Keep personal settings in ignored `CLAUDE.local.md` or `.claude/settings.local.json`.
