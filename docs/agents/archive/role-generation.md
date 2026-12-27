# Generated roles and read-only testing

## Baseline and acceptance

Work started on a clean `main` at `1b162b8`. All 16 agent checks passed on that baseline. During implementation, `main` advanced to `1bb0500` with a shared generator. This change uses that generator and its [role source](../../../tools/agent_config/roles.toml) for all 24 client definitions. Testers and reviewers have read-only access. The builders and test author retain their editing tools. No application, SDK or sibling checkout changes are involved.

## Assignments

| Owner | Scope | Dependency |
| --- | --- | --- |
| Primary | Role source, checker, generated files, CI, workflow, documentation and integration checks | Confirm client permission behavior |
| `role_tools` | Generator and configuration tests | Agreed role schema and paths |
| `reader_cli` | Codex launcher and launcher tests | Rendered restricted profiles |
| Independent reviewer | Read-only assessment of the complete change | Stable diff and test results |

## Evidence

The original role definitions failed all 12 tester and reviewer access checks. Codex exposed the roles as ordinary subagents and the other clients allowed shell tools. Against `1bb0500`, the extended generator tests exposed stale aliases, missing launcher files, accepted permission fields in the role source and writes through hard links. The checker accepted extra MCP metadata and duplicate roles in nested directories. The two-project fixture also wrote CRLF on Windows before checking for LF. It now writes the intended bytes explicitly.

The initial launcher test harness failed to start any restricted role. The first live CLI check then reported `on-request` despite a global approval flag. The regression test for an explicit `exec` policy failed on all six simulated role and platform combinations. The corrected command sets the policy on `exec` itself.

| Check | Result |
| --- | --- |
| `python -B tools/agent_config/generate.py --check` | All generated files matched. A second generation changed zero files. |
| `python -B -m unittest discover -s tools -p 'test_*.py'` | All 50 tests passed. They cover two disposable projects, drift, extra privileges, linked destinations, writable authoring roles and launcher arguments. The launcher tests also passed in a generated project without the renderer. |
| `python -B tools/check_agents.py`, header check and whitespace | Passed on Windows with Python 3.13. |
| Codex discovery | A fresh trusted profile passed strict startup. The prompt listed all four project skills and only the three writers as native subagents. |
| Windows file permissions | An ordinary process could write a disposable control file. Under `codex -c windows.sandbox=mxc sandbox --include-managed-config --permission-profile :read-only`, the same Python process could read it. Overwrite, creation and deletion each raised `PermissionError`. The control remained unchanged. |
| Codex CLI 0.180.0-alpha.5.1 | Both tester sessions started with read-only access and approval policy `never`. The graph tester ran the generator's check mode. The workspace tester read the assignment procedure. Both proposed cases for the primary agent. |
| Claude Code 2.1.333 | `claude plugin validate .claude --strict` and `claude plugin validate .agents --strict` passed. The latter also reported separate marketplace publication guidance for the shared skill folder. |

Gemini CLI and Antigravity were unavailable. Their tool lists were checked statically. Live delegation in those clients and Claude Code, native application trials and non-Windows sandbox checks were outside this configuration verification.

## Independent review

The read-only `change-reviewer` session reviewed staged tree `677dfce3` against `1bb0500`. It identified a migration issue with old Antigravity plugins. The setup checker accepted a previous plugin's shell-enabled reviewer under both its original and a renamed filename. The generator also accepted the old plugin in both modes. The new `previous_plugin` and `old_plugin` tests reproduced those failures. Both checks now reject the old definitions and accept an unrelated agent.
