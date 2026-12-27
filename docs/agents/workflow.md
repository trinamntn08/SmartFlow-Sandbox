# Shared agent workflow

Use the [repository rules](../../AGENTS.md) for ownership and checks. [Codex](../codex-setup.md), [Gemini and Antigravity](../gemini-setup.md) and [Claude Code](../claude-setup.md) share the same role instructions. Keep planning and review requests read-only unless the user also asks for edits.

| Request | Start with | Assignments |
| --- | --- | --- |
| Focused feature or fix | [Delivery](../../.agents/skills/smartflow-sandbox-deliver-feature/SKILL.md) | One builder owns the test and implementation. A separate reviewer checks the final change. |
| Dependent changes, test campaign or resumed work | [Orchestration](../../.agents/skills/smartflow-sandbox-orchestrate/SKILL.md) | Split by file and dependency. Choose testers for the affected behavior. |
| Review only | [Review](../../.agents/skills/smartflow-sandbox-review-change/SKILL.md) | Give an independent reviewer the baseline, diff and evidence. |

For example, “Use `$smartflow-sandbox-orchestrate` to investigate a rejected wire edit. Have both testers compare the retained graph with the workspace canvas after undo and redo. Report reproductions only.”

To resume an implementation, replace the placeholders with the agreed scope and record.

```text
$smartflow-sandbox-orchestrate Resume <requested change> from <task record>.
Compare the recorded baseline and test results with the checkout. Continue
the next ready step, retest open findings and obtain independent review.
Report the verified behavior, skipped checks and remaining decisions.
```

## Implement a change

Start from the user's requested outcome and the current Git baseline. Use the [project instructions](project.md) to identify the entry point, reference material, platform and applicable checks.

For each feature or fix, assign a builder and a different read-only reviewer. Use separate agents or sessions. The primary agent resolves shared contracts, schemas, workspace state and dependencies before dependent edits. Give each file one writer. For example, if `tdd-engineer` owns a shared fixture, route all edits to that file through that owner. Run independent assignments in batches within the client limit. Serialize work using the same ports, fixtures or build directory.

Follow the [shared TDD skill](../../.agents/skills/smartflow-sandbox-tdd/SKILL.md). A focused change needs no separate test author. For a shared acceptance case, confirm the test owner's expected failure before assigning the dependent implementation. Recheck the same assertion after integration. Verify documentation directly and use TDD for new checker behavior.

For dependent changes or a handoff, the primary agent maintains one task record in the location specified by the [project instructions](project.md). Include the relevant [handoff fields](handoff_template.md). On resume, compare the recorded revision, local edits and evidence with the working tree. A small fix can record the same evidence in the response. For read-only work, return it in the report.

Run the [required checks](../../AGENTS.md#checks) for the affected behavior. Exercise the actual target platform and record the commands, results and unavailable checks for this revision.

Update documentation when behavior, public interfaces, setup or commands change. Obtain [independent review](#review-a-change) of the integrated diff for every feature and fix. After verification and review, the primary agent follows the [Git workflow](../../AGENTS.md#git-and-scope) and reports the resulting behavior and material gaps.

## Read-only assignments

Use the restricted roles for `graph-tester`, `workspace-tester` and `change-reviewer`. The two builders and `tdd-engineer` keep their editing tools.

- In Codex, run [the launcher](../../tools/run_read_only.py) from the root with Python 3.11+ and a signed-in Codex CLI. For example, `python -B tools/run_read_only.py graph-tester "Check the supplied graph and propose a rejection case."` Use a fresh invocation for each assignment. The launcher checks the installed roles and starts a read-only session with approvals disabled. On Windows it requires MXC. Never load these profiles into a writable subagent.
- In Claude Code, Gemini CLI and Antigravity, select the named project agent with its restricted tool list. These roles have no shell or file editing tools. Antigravity also allows sending the result to the parent.
- Provide the baseline, relevant paths, diff and evidence directly when a tool cannot retrieve them. If a restricted session is unavailable, report the gap. Never retry as a writable agent.

Testers design cases and independently assess results. The primary agent runs builds, UI actions and checks requiring writes, then returns the steps, input, observed output and logs to the tester. Reviewers request missing evidence from the primary. Separate supplied evidence from direct observations.

## Exploratory testing

Use the relevant tester for a risky change and both when an edit crosses the graph and SmartFlow UI boundary. Choose testers who did not author the change. If independent testing is unavailable, run feasible checks directly and label them as self-checks. Independent review is still required for features and fixes.

Give each [read-only tester](#read-only-assignments) a passing control, an observable expectation, a time or iteration limit and the same stable candidate. Identify the commit, any working diff including new files, build and platform. The primary agent uses separate scratch space, project copies and output paths for each trial. Use the same isolated profile for a restart within a trial.

- Give `graph-tester` the [engine cases](project.md#graph-tester), including expected results, rejection and retained data.
- Give `workspace-tester` the [interface cases](project.md#workspace-tester) on the same input. Compare the interface, current run and restored state.

Vary one condition at a time. Stop a trial on a hang, crash or uncontrolled growth. Keep sources, the Git index, personal profiles and external services untouched. Report attempted cases, limits and gaps even when all pass. Label each observation with its platform and record source-only evidence separately. Record any missing platform or fixture.

For each finding, report the candidate, smallest input and steps, seed when relevant, frequency, expected and actual behavior, impact and confidence. The primary agent routes a confirmed defect through the test-first cycle. Repeat the original sequence on the corrected build with the original tester where available. Invalidate affected evidence after edits and keep intermittent failures visible.

## Review a change

Give `change-reviewer` the base commit, stable diff including new files, authors, acceptance criteria and test results. A contributor to the change, including its tests, must decline the review. The reviewer follows [smartflow-sandbox-review-change](../../.agents/skills/smartflow-sandbox-review-change/SKILL.md), stays read-only and reports defects with locations, triggers and impact.

Send findings back to the builder. Repeat verification and independent review on the corrected diff. Record who reviewed which revision and the outcome. If an independent session is unavailable, leave review pending with a handoff. Do not publish a feature or fix while review is pending.

## Maintain this setup

The [shared source](https://github.com/trinamntn08/SmartFlow-Sandbox/tree/main/tools/agent_config) owns role text, client tool lists, skills, wrappers, the shared section of AGENTS.md, this workflow, handoff template and checker. The generated files are committed so a normal checkout works offline. Edit shared behavior once in that source and regenerate. See the [update procedure](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/main/tools/agent_config/README.md).

Keep repository instructions outside the shared markers in [AGENTS.md](../../AGENTS.md). Edit [project.md](project.md) for role-specific paths, examples and commands. The [local profile](project.toml) supplies names, links, ignored local paths and credential exclusions. Keep client permissions and plugin metadata local. Changes to ordinary project guidance need no generation.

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

The [checker](../../tools/check_agents.py) verifies role parity, Codex role placement, restricted tool lists, skill references, Claude wrappers, links and paths. Its [tests](../../tools/test_check_agents.py) exercise broken copies in temporary directories. The [launcher tests](../../tools/test_run_read_only.py) check both Windows and Linux arguments without starting a model session. Verify actual client discovery and sandbox behavior separately.
