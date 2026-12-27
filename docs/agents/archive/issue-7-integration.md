# Agent configuration and Claude usage report

## Baseline and acceptance

[Issue #7](https://github.com/trinamntn08/SmartFlow-Sandbox/issues/7) was the only open issue when work started on clean `main` at `ce11f20`. Its two attachments target this checkout in order. The staged trees matched the supplied Git file IDs for [agent setup](https://github.com/user-attachments/files/36890258/08-agent-setup.md) and then the [usage report](https://github.com/user-attachments/files/36890647/09-agent-usage-report.md) before the integration checks. Only agent setup, tools, tests and documentation are in scope.

| Input | Expected result |
| --- | --- |
| Generate two disposable projects | Six roles in Codex, Claude Code and Antigravity, full matching skills and no duplicate script templates |
| Claude reviewer running `git diff --stat`, a write command, a pipeline or a broken hook | Allow only the plain inspection command |
| Read-only Codex launch with no model, a model name or an option in its place | Use the default or specified model with the same restrictions and reject invalid names |
| Untracked and staged drafts with a broken link | List the untracked draft and reject the staged draft |
| Synthetic Claude run with one reply after two minutes | One run, two minutes, 2,000 new input tokens, 3,000 cached and 1,000 output |
| Resumed logs, date filters, missing usage fields and no runs | Avoid double counting, filter by start date and report unavailable data |

## Ownership and test evidence

The primary agent integrated the shared generator, checker, profiles and documentation. The tooling builder owned the launcher, guard and their tests, including the generator and checker tests. The usage builder owned the report and its tests. Both builders worked from the issue attachments.

- On the baseline, all 50 existing tests passed. The new two-project, permission and model cases exposed a Claude skill stub, missing guard and unsupported model option. The checker accepted disabled hooks and rejected a broken link in an untracked note. All 61 setup tests then passed, including Git Bash hook checks.
- Before adding the usage script, the synthetic command could not produce the expected totals. All 18 report tests and the two-minute command passed after integration, including probes with a temporary home and a custom Claude configuration directory.
- On Windows, running the report tests before `test_links_skip_untracked_notes` broke both Git fixtures. Restoring the process environment lost an empty Git configuration value. The fixture now substitutes a private environment mapping.

## Verification and independent review

On Windows with Python 3.13.14, the generator's `--check`, agent checker, header checker, whitespace checks and all 79 tests passed. A live `graph-tester` launch with `--model` reported read-only access and approval policy `never` and returned the expected Number scale results. The default local report found no Claude runs. No session data is committed.

The integration keeps legacy Gemini overrides ignored and documents how to check the Antigravity tool names locally. Claude Code and Antigravity were unavailable for live client checks. The app, SDK, build and architecture are unchanged, so CTest and native application trials were outside this check.

The read-only `change-reviewer` session reviewed staged tree `e3b1383e` against `ce11f20`. Its three findings were reproduced and corrected.

- An old log missing a token count blocked a recent report. The report now checks the local start date of each merged run before measuring usage. It still flags missing counts on included runs.
- An untracked `docs/draft-setup.md` containing a missing path failed the instruction check. The link and instruction checks now use the same list of drafts. The checker accepted the untracked draft and rejected it after staging in a disposable checkout.
- The date test failed under simulated UTC+12. It now derives the expected date from the fixture timestamp. All 19 report tests passed locally and under simulated UTC+12, UTC+14 and UTC−12.

The corrected tree `b2f61a2f` passed all 81 tests and the source checks. A second read-only `change-reviewer` session confirmed all three corrections and reported no further findings. Separate temporary exports of the archive and setup changes passed their generation and setup checks and all 50 and 62 tests respectively.
