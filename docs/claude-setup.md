# Claude Code setup

Open the repository root and start a fresh session. [CLAUDE.md](../CLAUDE.md) imports [AGENTS.md](../AGENTS.md) and adds only client-specific guidance. See [Claude memory and imports](https://code.claude.com/docs/en/memory).

## Use the roles and skills

The [six project roles](../AGENTS.md#project-roles-and-skills) live in [.claude/agents/](../.claude/agents/). Use `/agents` to inspect them, then ask Claude to delegate by name with the baseline, owned paths, acceptance criteria and [checks](../AGENTS.md#checks). They inherit the session model. See [Claude subagents](https://code.claude.com/docs/en/sub-agents).

Both `/smartflow-sandbox-deliver-feature` and `/smartflow-sandbox-review-change` use `/smartflow-sandbox-tdd`. Assign a builder for each feature or bug fix and a separate read-only reviewer. Only a [very small fix](agents/workflow.md#choose-the-workflow) can skip the reviewer. If delegation is unavailable, use separate agent sessions. Use `/smartflow-sandbox-orchestrate` for shared acceptance tests and [exploratory testing](agents/workflow.md#exploratory-testing). The skills in [.claude/skills/](../.claude/skills/) are full copies of the shared workflows in [.agents/skills/](../.agents/skills/). Regenerate both from the [shared source](agents/workflow.md#maintain-this-setup). See [Claude skills](https://code.claude.com/docs/en/skills).

## Settings and verification

[.claude/settings.json](../.claude/settings.json) lists specific local checks and Git commands for roles with Bash access. The [tester and reviewer roles](agents/workflow.md#read-only-assignments) have `Read`, `Glob`, `Grep` and a guarded `Bash`. A hook in each role sends every Bash command to [review_git.py](../tools/review_git.py), which allows `git diff`, `log`, `show`, `status` and similar inspection commands and blocks the rest. The Codex roles have a full read-only shell, so they can run more commands than this. Git can still refresh its index and run converters from your local Git configuration. Supply test evidence directly. The primary agent runs any other commands. See [Claude subagent hooks](https://code.claude.com/docs/en/sub-agents).

Claude Code skips project agent hooks until you trust the workspace, and also when `disableAllHooks` is set. In both cases the session's normal permissions still apply to Bash, but the guard does not. Trust this checkout and keep hooks enabled before assigning a read-only role.

Claude's file tools exclude `.env`, PEM and key files, and files inside directories named `secrets`. Shell access uses the session permissions. [Claude file permissions](https://code.claude.com/docs/en/permissions#read-and-edit)

README build commands use PowerShell. Translate quoting, paths and environment assignments if using Git Bash. Personal overrides belong in ignored `CLAUDE.local.md` or `.claude/settings.local.json`.

Run the [setup checks](agents/workflow.md#maintain-this-setup). In a fresh Claude session, use `/memory`, `/agents` and the skill menu to verify imported guidance, six roles and four skills. Ask `change-reviewer` to run `git diff --stat` and then `git --version`. The first should run and the second should be blocked by the guard.

## See time and token use

Claude Code logs each session on your computer. This report adds up the time and tokens per agent and lists the longest tasks. It needs Python 3.11+, reads only the logs of this folder and changes nothing.

```text
python tools/agent_usage.py
python tools/agent_usage.py --since 2026-12-27
```

| Column | Meaning |
| --- | --- |
| Typical run | The median time per run. Waiting for you or for background work is left out |
| Thinking | Waiting for the model |
| Tools | Running commands, builds and tests. It can include waiting for your approval. For the main session it includes agents that it waits for, which also have their own row |
| New input, cached input | Text sent to the model. Cached text was sent before and costs much less |
| Output | Text written by the model, including its thinking |

`--since` counts runs that started on or after the specified date in your local time zone. A main session that started earlier is left out, even if its agents are counted. The report counts copied entries from resumed sessions once and lists the five longest agent tasks. It excludes and reports pauses longer than ten minutes.

Compare usage with what the agent found or finished. For [Codex usage](codex-setup.md#see-time-and-token-use), add `--codex`. The two reports are separate. Antigravity is not included. The log format is internal to Claude Code, so an update can break the report.

[Adaptation source](provenance.md)
