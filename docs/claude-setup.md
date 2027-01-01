# Claude Code setup

## Get started

Read the [local role instructions](agents/project.md) and [repository map](../AGENTS.md#repository-map).

- Open the repository root in a fresh session. [CLAUDE.md](../CLAUDE.md) imports [AGENTS.md](../AGENTS.md).
- Trust the workspace and keep hooks enabled. The read-only command guard requires both.
- Make Python 3.11+ available as `python`.
- Keep personal overrides in `CLAUDE.local.md` or `.claude/settings.local.json`.

## Use the skills

- Implement a feature or fix with a failing test first using `/smartflow-sandbox-implement`.
- Investigate uncertain behavior using `/smartflow-sandbox-test`.
- Request independent review using `/smartflow-sandbox-review`.
- Coordinate parallel work or handoffs using `/smartflow-sandbox-orchestrate`.
- Ask for a visual explanation of a module, architecture or code flow. Select `/smartflow-sandbox-explain` explicitly when needed.

## Read-only roles

- Assign `tester` or `reviewer` by name with [one complete brief](agents/workflow.md#read-only-assignments).
- These roles can read and search files. The [Bash guard](../tools/review_git.py) allows one Git inspection command at a time. It refuses arguments naming a path that a `Read` rule denies. It cannot hide such a file from the diff of a whole commit.
- The primary agent runs other commands. [File restrictions](../.claude/settings.json) apply to file tools. Shell access follows session permissions.

Claude's file tools exclude `.env`, PEM and key files, and files inside directories named `secrets`. Shell access uses the session permissions. [Claude file permissions](https://code.claude.com/docs/en/permissions#read-and-edit)

README build commands use PowerShell. Translate quoting, paths and environment assignments if using Git Bash. Personal overrides belong in ignored `CLAUDE.local.md` or `.claude/settings.local.json`.

## Verify the setup

- Run the [configuration checks](../AGENTS.md#checks).
- Use `/memory` to confirm the imported rules and `/agents` to check all [three roles](../.claude/agents/).
- Check the skill menu for all [five skills](../.claude/skills/).
- Ask `reviewer` to run `git diff --stat`, then `git --version` separately. The first should run and the second should be blocked.
- If both run, check workspace trust and make sure `disableAllHooks` is off before assigning read-only work.

## See time and token use

- **Multi-agent work or requested details** — Run `python -B tools/agent_usage.py --task` before replying.
- **Project history** — Run `python tools/agent_usage.py`. Add `--since YYYY-MM-DD` to filter by start date.

[Shared workflow](agents/workflow.md) · [Task reports](agents/workflow.md#report-task-usage) · [Adaptation source](provenance.md)
