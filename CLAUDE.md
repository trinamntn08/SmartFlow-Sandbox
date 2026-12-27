@AGENTS.md

## Claude Code

Use the shared repository rules above. Assign roles from `.claude/agents/` by name with the Agent tool. For each feature and bug fix, use a builder and a separate reviewer. Only a [very small fix](docs/agents/workflow.md#choose-the-workflow) can skip the reviewer. The commands `/smartflow-sandbox-orchestrate`, `/smartflow-sandbox-deliver-feature`, `/smartflow-sandbox-tdd` and `/smartflow-sandbox-review-change` run the same skills as `.agents/skills/`.

See [Claude setup](docs/claude-setup.md). Keep personal settings in ignored `CLAUDE.local.md` or `.claude/settings.local.json`.
