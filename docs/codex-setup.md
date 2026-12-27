# Codex / GPT setup

Open the repository root in a fresh session after updating. [AGENTS.md](../AGENTS.md) supplies shared rules. The [project config](../.codex/config.toml) caps spawned threads at three, excluding the primary agent. The three roles in [.codex/agents/](../.codex/agents/) inherit the active session's permissions. They are `ui-builder`, `domain-builder` and `tdd-engineer`.

## Read-only roles

Codex [custom subagents](https://learn.chatgpt.com/docs/agent-configuration/subagents) inherit permissions even when an agent file specifies a sandbox. The [launcher](../tools/run_read_only.py) reads the three profiles in [.codex/read-only/](../.codex/read-only/) and starts a separate [non-interactive session](https://learn.chatgpt.com/docs/non-interactive-mode) for each assignment. Keep these profiles outside the subagent discovery directory.

Use Python 3.11+ and a signed-in Codex CLI on PATH outside this checkout. On Windows the launcher requires `codex.exe` and [Windows MXC](https://learn.chatgpt.com/docs/windows/windows-sandbox). The launcher passes the role and assignment as UTF-8 input. It accepts a quoted assignment or piped text. Each invocation uses the CLI account and can consume model usage.

```powershell
python -B tools/run_read_only.py graph-tester "Propose two invalid wiring trials for Number scale."
python -B tools/run_read_only.py workspace-tester "Check the expected undo and recovery sequence for the same graph."
python -B tools/run_read_only.py change-reviewer "Review the staged diff against HEAD. Check the evidence in the task record."
```

Give the reviewer the actual baseline, authors, acceptance criteria, candidate and evidence. The test roles can read fixtures and inspect outputs. The primary agent performs [trials requiring writes](agents/workflow.md#read-only-assignments).

The launcher sets `sandbox=read-only` and `approval_policy=never`. It skips user configuration and local execution rules, disables plugins, apps, hooks, computer use, web search and delegation, and does not request project trust. A model or reasoning effort from your user configuration does not apply. The CLI default model is used unless you add `--model <name>`. Check the startup report for `sandbox: read-only` and `approval: never`. If the CLI or sandbox fails, report the gap. Never retry with writable permissions.

## Shared skills

The [shared skills](../.agents/skills/) include `$smartflow-sandbox-deliver-feature`, `$smartflow-sandbox-review-change`, `$smartflow-sandbox-tdd` and `$smartflow-sandbox-orchestrate`. For example, “Use `$smartflow-sandbox-deliver-feature` for the workspace fix. Have `ui-builder` reproduce the bug with a failing test, fix it and verify the Qt journey. Use the read-only launcher for independent review.”

## Verify the setup

Run the [setup checks](agents/workflow.md#maintain-this-setup). Confirm a new trusted session discovers only the three project writers and all four skills. The three commands above exercise the restricted profiles separately. See the [verification record](agents/archive/role-generation.md).

[Adaptation source](provenance.md)
