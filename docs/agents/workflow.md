# Shared agent workflow

Start with the requested outcome, Git baseline and existing edits. Keep planning and review requests read-only unless the user also asks for edits. For [review only](../../.agents/skills/smartflow-sandbox-review-change/SKILL.md), give an independent reviewer the baseline, diff and evidence.

## Choose the workflow

Choose by impact, even for a one-line change. If the scope grows, switch to the appropriate workflow before continuing.

| Work | Example | Who does what |
| --- | --- | --- |
| Routine editorial edit | Correct a README typo, repair a documentation link or format a Markdown table without changing its meaning. | The primary agent edits, checks the result and reports it. Skip delegation, a separate review and a task record. |
| Very small fix | Correct a wrong label or a wrong comparison in one function. | The owner follows [TDD](../../.agents/skills/smartflow-sandbox-tdd/SKILL.md), runs the checks and rereads the diff. Skip the separate review and say so in the report. |
| Focused change | Fix a validation message or add a control. | Use [delivery](../../.agents/skills/smartflow-sandbox-deliver-feature/SKILL.md). One owner handles the change and its tests. A separate `change-reviewer` checks the final diff and evidence. |
| Risky or dependent change | Change how projects are saved, or update graph behavior and the workspace together. | Use [orchestration](../../.agents/skills/smartflow-sandbox-orchestrate/SKILL.md). Split ownership as needed, add [exploratory testing](#exploratory-testing) for affected behavior and obtain independent review. |

Only standalone documentation edits that preserve meaning qualify as routine. This excludes UI text, code, tests, configuration and changes to instructions or public contracts. A very small fix changes a few lines in one source file plus its test. It leaves saved formats, recovery, public headers, execution, threading, process bridges, dependencies, build files and agent setup alone. Judge the whole request and do not split a larger change to qualify. If unsure, get a review. Every feature and bug fix requires [TDD](../../.agents/skills/smartflow-sandbox-tdd/SKILL.md). All except very small fixes require [independent review](#review-a-change).

All edits follow the [required checks](../../AGENTS.md#checks) and [Git rules](../../AGENTS.md#git-and-scope). For routine edits, verify affected links, examples and formatting, check the diff and finish here.

## Implement a change

Use the [repository map](../../AGENTS.md#repository-map) for ownership and the [project instructions](project.md) for platform checks. Give each worker the baseline, dependencies, exclusive files or read-only scope, acceptance criteria, compatibility constraints and checks. Resolve shared contracts and state first. Run at most three workers at a time, which is also the Codex limit. Give each file one writer and serialize work that shares ports, fixtures or build directories.

For a focused change, report the evidence in the response. For dependent changes or a handoff, maintain one [task record](handoff_template.md) in the project location. Use orchestration for test campaigns and handoffs. On resume, compare the recorded revision, local edits and evidence with the checkout.

Verify documentation directly. Use TDD for new checker behavior. When `tdd-engineer` owns a shared case, confirm its expected failure before assigning dependent implementation and repeat the assertion after integration. Exercise the actual target platform, update affected documentation and give the reviewer the commands, results and any unavailable checks.

## Read-only assignments

Use the restricted roles for `graph-tester`, `workspace-tester` and `change-reviewer`. The two builders and `tdd-engineer` keep their editing tools.

- In Codex, run [the launcher](../../tools/run_read_only.py) from the root with Python 3.11+ and a signed-in Codex CLI. For example, `python -B tools/run_read_only.py graph-tester "Check the supplied graph and propose a rejection case."` Use a fresh invocation for each assignment. The launcher checks the installed roles and starts a read-only session with approvals disabled. On Windows it requires MXC. Never load these profiles into a writable subagent.
- In Claude Code, select the named project agent. It can read and search files. Its Bash calls pass through [a command guard](../../tools/review_git.py) that allows one Git inspection command at a time, such as `git diff` or `git log`, and blocks everything else. Accept the workspace trust prompt first, because Claude Code skips the guard in an untrusted folder. Python must be available as `python`. Otherwise the guard blocks every command.
- In Antigravity, select the named project agent. It can read and search files and send the result to the parent. It has no shell, so save the complete diff to a file, including new files, and give the agent its path.
- Provide the baseline, relevant paths and evidence directly when a tool cannot retrieve them. If a restricted session is unavailable, report the gap. Never retry as a writable agent.

Testers design cases and independently assess results. The primary agent runs builds, UI actions and checks requiring writes, then returns the steps, input, observed output and logs to the tester. Reviewers request missing evidence from the primary. Separate supplied evidence from direct observations.

## Exploratory testing

Use the relevant tester for a risky change and both when an edit crosses the graph and SmartFlow UI boundary. Choose testers who did not author the change. If independent testing is unavailable, run feasible checks directly and label them as self-checks. This does not replace a required independent review.

Give each [read-only tester](#read-only-assignments) a passing control, an observable expectation, a time or iteration limit and the same stable candidate. Identify the commit, any working diff including new files, build and platform. The primary agent uses separate scratch space, project copies and output paths for each trial. Use the same isolated profile for a restart within a trial.

- Give `graph-tester` the [engine cases](project.md#graph-tester), including expected results, rejection and retained data.
- Give `workspace-tester` the [interface cases](project.md#workspace-tester) on the same input. Compare the interface, current run and restored state.

Vary one condition at a time. Stop a trial on a hang, crash or uncontrolled growth. Keep sources, the Git index, personal profiles and external services untouched. Report attempted cases, limits and gaps even when all pass. Label each observation with its platform and record source-only evidence separately. Record any missing platform or fixture.

For each finding, report the candidate, smallest input and steps, seed when relevant, frequency, expected and actual behavior, impact and confidence. The primary agent routes a confirmed defect through the test-first cycle. Repeat the original sequence on the corrected build with the original tester where available. Invalidate affected evidence after edits and keep intermittent failures visible.

## Review a change

Give `change-reviewer` the base commit, stable diff including new files, authors, acceptance criteria, test list and test results. Leave out the reasoning behind the implementation so that the reviewer judges the change itself. A contributor to the change, including its tests, must decline the review. The reviewer follows [smartflow-sandbox-review-change](../../.agents/skills/smartflow-sandbox-review-change/SKILL.md), stays read-only and reports defects with locations, triggers and impact.

Send findings back to the owner. Repeat verification and independent review on the corrected diff. Record who reviewed which revision and the outcome. If an independent session is unavailable, leave review pending with a handoff. Do not publish while required review is pending.

## Maintain this setup

The [shared source](https://github.com/trinamntn08/SmartFlow-Sandbox/tree/main/tools/agent_config) owns role text, client tool lists, skills, the shared section of AGENTS.md, this workflow and the handoff template. The checker, launcher, command guard and their tests live in `tools/` and are copied to other projects unchanged. The generated files are committed so a normal checkout works offline. Edit shared behavior once in that source and regenerate. See the [update procedure](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/main/tools/agent_config/README.md).

Keep repository instructions outside the shared markers in [AGENTS.md](../../AGENTS.md). Edit the [repository map](../../AGENTS.md#repository-map) for folder ownership and [project.md](project.md) for role-specific examples and commands. The [local profile](project.toml) supplies names, links, ignored local paths and credential exclusions. Keep client permissions and plugin metadata local. Changes to ordinary project guidance need no generation.

From SmartFlow-Sandbox, run `python tools/agent_config/generate.py` for this repository alone. Add `--check` to report differences without writing files. To update both projects with Python 3.11+, substitute your actual checkout paths.

```sh
python tools/agent_config/generate.py . ../SmartSmash
python tools/agent_config/generate.py --check . ../SmartSmash
```

When updating SmartSmash, set the shared generator checkout in its [CI workflow](https://github.com/trinamntn08/SmartSmash/blob/main/.github/workflows/source-checks.yml) to the reviewed SmartFlow-Sandbox commit. Normal client sessions use the committed files without fetching anything.

Run the [source checks](../../.github/workflows/source-checks.yml) for the agent setup from the root with Python 3.11+ and Git.

```text
python tools/check_agents.py
python -B -m unittest discover -s tools -p 'test_*.py'
git diff --check
```

The [checker](../../tools/check_agents.py) verifies role parity, Codex role placement, restricted tool lists, the Claude command guard, skill references, Claude's skill copies, links and paths. It skips untracked notes and lists them. Stage a new document before relying on the link check. Its [tests](../../tools/test_check_agents.py) exercise broken copies in temporary directories. The [launcher tests](../../tools/test_run_read_only.py) check both Windows and Linux arguments without starting a model session. The [guard tests](../../tools/test_review_git.py) check which commands Claude's read-only roles can run. Verify actual client discovery and sandbox behavior separately.
