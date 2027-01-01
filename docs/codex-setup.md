# Codex setup

## Get started

Read the [local role instructions](agents/project.md) and [repository map](../AGENTS.md#repository-map).

- Open the repository root in a fresh, trusted session. Codex reads [AGENTS.md](../AGENTS.md).
- Install Python 3.11+ and sign in to the Codex CLI. Keep the CLI on `PATH` outside the checkout.
- On Windows, use `codex.exe` with [Windows MXC](https://learn.chatgpt.com/docs/windows/windows-sandbox).

## Use the skills

- Implement a feature or fix with a failing test first using `$smartflow-sandbox-implement`.
- Investigate uncertain behavior using `$smartflow-sandbox-test`.
- Request independent review using `$smartflow-sandbox-review`.
- Coordinate parallel work or handoffs using `$smartflow-sandbox-orchestrate`.
- Ask for a visual explanation of a module, architecture or code flow. Select `$smartflow-sandbox-explain` explicitly when needed.

## Read-only roles

- [The developer](../.codex/agents/) inherits session permissions. Keep [read-only profiles](../.codex/read-only/) out of the developer directory.
- Run the [launcher](../tools/run_read_only.py) separately for each `tester` or `reviewer` assignment.
- Give [one complete brief](agents/workflow.md#read-only-assignments). A launcher run cannot ask for more. The primary agent handles writes.
- Each run uses your CLI account and skips user settings. Report failures. Never retry with write access.

```sh
python -B tools/run_read_only.py --usage reviewer "Review the staged diff against HEAD and flag missing tests."
```

## Verify the setup

- Run the [configuration checks](../AGENTS.md#checks).
- Check for [five skills](../.agents/skills/) and one writable project agent, `developer`.
- To inspect the launcher's startup report, omit `--usage` for a test run. Expect `sandbox: read-only` and `approval: never`.
- Confirm `codex exec --help` lists `--web-search` with `disabled`. A CLI that rejects the isolation options must be updated before use. An empty answer or incomplete event stream leaves the review pending. A complete answer with unavailable usage is still usable.

## See time and token use

- **Multi-agent work or requested details** — Run `python -B tools/agent_usage.py --codex --task` before replying. Report each launcher's `--usage` line separately.
- **Project history** — Run `python tools/agent_usage.py --codex`. Add `--since YYYY-MM-DD` to filter by start date.
- **Compressed logs** — Use Python 3.14+ or install `backports.zstd` on Python 3.11–3.13.

[Shared workflow](agents/workflow.md) · [Task reports](agents/workflow.md#report-task-usage) · [Adaptation source](provenance.md)
