@AGENTS.md

## Claude Code

Use the shared repository rules above. Assign roles from `.claude/agents/` by name with the Agent tool. For each feature and bug fix, use a builder and a separate reviewer. The commands `/smartflow-sandbox-orchestrate`, `/smartflow-sandbox-deliver-feature`, `/smartflow-sandbox-tdd` and `/smartflow-sandbox-review-change` wrap the shared skills in `.agents/skills/`.

Build examples use PowerShell. When using Bash, translate paths and environment syntax for that shell. See [Claude setup](docs/claude-setup.md). Keep personal settings in ignored `CLAUDE.local.md` or `.claude/settings.local.json`.
