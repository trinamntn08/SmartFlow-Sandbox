# Shared agent workflow

## Choose the workflow

Use [AGENTS.md](../../AGENTS.md) for role selection and review triggers. Apply the smallest workflow that covers the request. Reassess whenever scope changes.

| Example | Action |
| --- | --- |
| Correct a README typo | Work alone and check wording, examples, links and whitespace. |
| Fix a private counting error | Use [implement](../../.agents/skills/smartflow-sandbox-implement/SKILL.md) with a regression test. |
| Add a routine feature across eight files | Implement it, then obtain [review](../../.agents/skills/smartflow-sandbox-review/SKILL.md) because of its size. |
| Keyboard focus remains uncertain | Use [test](../../.agents/skills/smartflow-sandbox-test/SKILL.md) with an independent tester. |
| Adjust a permission with complete test coverage | Obtain [review](../../.agents/skills/smartflow-sandbox-review/SKILL.md) even for a single line. |
| Migrate records with uncertain recovery | Assign both a tester and a separate reviewer. |
| Implement independent UI and data work | Agree on the contract, then [orchestrate](../../.agents/skills/smartflow-sandbox-orchestrate/SKILL.md) if splitting work helps. |

Only the primary agent delegates. When a worker is unavailable, the primary agent can implement directly. Never replace a restricted role with a writable worker. For a dependent task or handoff, use one [task record](handoff_template.md).

## Read-only assignments

Use a fresh session for each independent assignment. Put everything in one brief. A missing fact costs another session. Provide the stable candidate, expected behavior, relevant paths and verification evidence, or the [task record](handoff_template.md) that holds them. Keep client restrictions active.

- **Codex** requires a signed-in CLI, Python 3.11+ and MXC on Windows. From the project root run `python -B tools/run_read_only.py --usage tester "Design trials for the affected behavior."` or `python -B tools/run_read_only.py --usage reviewer "Review the staged diff against HEAD and supplied evidence."` Include the actual scope and evidence in the assignment. Keep restricted profiles outside the writable agents directory.
- **Claude Code** requires trusted workspace hooks and Python on PATH. The [command guard](../../tools/review_git.py) permits one Git inspection at a time and refuses paths that a `Read` rule denies. It cannot hide such a file from the diff of a whole commit, so keep secrets out of history. Stop if hooks are disabled.
- **Antigravity** restricts tools to reading, searching and reporting. Supply a complete diff file including new files.

## Exploratory testing

Use a noncontributing tester, who states the passing result of each trial. The primary agent runs builds, UI actions and checks requiring writes on disposable inputs. When a result is unclear, return the steps, observations and limits for assessment. Follow the [testing guide](testing.md). If a tester is unavailable, label self-checks and report the gap. Required review still applies.

## Review a change

Send a noncontributing reviewer the final diff including new files and the [task record](handoff_template.md). It holds the baseline, authors, acceptance criteria, the failing test with its passing rerun, results and gaps. Leave out implementation rationale. The reviewer must decline if they authored tests, code or integration changes. Switching roles within one session cannot establish independence.

Return findings to the owner. After corrections repeat affected checks. A fresh reviewer then checks the earlier findings and the correction. Review the complete diff again when a correction touches a review trigger. After two unsuccessful rounds, report unresolved findings and involve the user if a decision is needed. The review requirement still applies. Record the reviewer, revision and outcome. When required review is unavailable, leave a handoff with review pending and do not publish.

## Report task usage

Skip automatic usage reports for routine solo work. For a multi-agent task, include one compact summary with elapsed or estimated active time and new input, cached input and output tokens. For benchmarks or on request, show each agent separately.

- Codex uses `python -B tools/agent_usage.py --codex --task`. Include each separate launcher's usage line once.
- Claude Code uses `python -B tools/agent_usage.py --task`, including subagents.
- Antigravity uses client measurements.

Run once before replying. Mark missing measurements unavailable. Times can overlap. Do not sum active times or share raw prompts, logs or session identifiers.

## Maintain this setup

Follow the [shared configuration procedure](../../tools/agent_config/README.md). In a pinned project run `python -B tools/agent_config/verify.py`. Change shared rules in the private template and update projects through reviewed snapshots. Keep role text identical across clients and leave model selection to the client. Preserve local settings and apply [formatting checks](../../tools/agent_config/README.md#format-c-code) to changed C++ lines.
