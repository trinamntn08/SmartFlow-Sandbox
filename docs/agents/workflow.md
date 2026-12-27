# Shared agent workflow

Use the [repository rules](../../AGENTS.md) for ownership and checks. [Codex](../codex-setup.md), [Gemini and Antigravity](../gemini-setup.md) and [Claude Code](../claude-setup.md) share the same role instructions. Keep planning and review requests read-only unless the user also asks for edits.

| Request | Start with | Assignments |
| --- | --- | --- |
| Focused feature or fix | [Delivery](../../.agents/skills/smartflow-sandbox-deliver-feature/SKILL.md) | One builder owns the test and implementation. A separate reviewer checks the final change. |
| Dependent changes, test campaign or resumed work | [Orchestration](../../.agents/skills/smartflow-sandbox-orchestrate/SKILL.md) | Split by file and dependency. Choose testers for the affected behavior. |
| Review only | [Review](../../.agents/skills/smartflow-sandbox-review-change/SKILL.md) | Give an independent reviewer the baseline, diff and evidence. |

For example, “Use `$smartflow-sandbox-orchestrate` to investigate a rejected wire edit. Have both testers compare the retained graph with the native canvas after undo and redo. Report reproductions only.”

To resume an implementation, replace the placeholders with the agreed scope and record.

```text
$smartflow-sandbox-orchestrate Resume <requested change> from <task record>.
Compare the recorded baseline and test results with the checkout. Continue
the next ready step, retest open findings and obtain independent review.
Report the verified behavior, skipped checks and remaining decisions.
```

## Implement a change

Start from the user's requested outcome and the current Git baseline. Identify the entry point: native workspace widget, embedded Qt host, native runner or Python registry. Read [host integration](../integration.md) for public interfaces and [verification](../verification.md) for existing behavior and evidence.

For each feature or fix, assign a builder and a different read-only reviewer. Use separate agents or sessions. The primary agent resolves shared headers, schemas, workspace state and build registration before dependent edits. Give each file one writer. For example, if `tdd-engineer` owns `tests/core.cpp`, route all edits to that file through that owner. Run independent assignments in batches within the client limit. Serialize work using the same build directory or native desktop.

Follow the [shared TDD skill](../../.agents/skills/smartflow-sandbox-tdd/SKILL.md). A focused change needs no separate test author. For a shared acceptance case, confirm the test owner's expected failure before assigning the dependent implementation. Recheck the same assertion after integration. Verify documentation directly and use TDD for new checker behavior.

For dependent changes or a handoff, the primary agent maintains one [task record](handoff_template.md) in `docs/agents/`. On resume, compare the recorded revision, local edits and evidence with the working tree. A small fix can record the same evidence in the response. For read-only work, return it in the report.

Use the existing CMake/CTest and Python commands in [README.md](../../README.md). UI work needs observation in the native application with an isolated data directory (`SMARTFLOW_TEST_DATA_DIR`). Packaging or SDK work also needs the installed runtime and external host checks. Record actual commands, results and unavailable checks; historical evidence is not evidence for a new change.

Update documentation when behavior, public interfaces, setup or commands change. Obtain [independent review](#review-a-change) of the integrated diff for every feature and fix. After verification and review, the primary agent follows the [Git workflow](../../AGENTS.md#git-and-scope) and reports the resulting behavior and material gaps.

## Exploratory testing

Use the relevant tester for a risky change and both when an edit crosses the graph and native workspace boundary. Choose testers who did not author the change. If independent testing is unavailable, run feasible checks directly and label them as self-checks. Independent review is still required for features and fixes.

Give each tester a passing control, an observable expectation, a time or iteration limit and the same stable candidate. Identify the commit, any working diff including new files, build and platform. Give each tester separate scratch space, project copies and output paths. Set `SMARTFLOW_TEST_DATA_DIR` to a fresh directory for each native trial. Keep that directory for the restart step of the trial.

| Tester | Example using [Number scale](../../README.md#your-first-run) |
| --- | --- |
| `graph-tester` | Check that 7 times 3 gives 21. Change the factor to 5 and expect 35. Try an invalid connection, compare the retained wiring and IDs with the pre-edit graph, then rerun and check the settled output. |
| `workspace-tester` | Commit the same factor edit in the native window and run. Check 35 before undo. Try a self-cycle and confirm that the original wire remains. Undo once, run and check 21. Redo, run and check 35. Close, reopen and check the recovered factor and wiring. |

Vary one condition at a time. Stop a trial on a hang, crash or uncontrolled growth. Keep sources, the Git index, personal profiles and external services untouched. Report attempted cases, limits and gaps even when all pass. Label native, offscreen and source-only results separately. If a matching build or graphical session is unavailable, state which observations remain unverified.

For each finding, report the candidate, smallest input and steps, seed when relevant, frequency, expected and actual behavior, impact and confidence. The primary agent routes a confirmed defect through the test-first cycle. Repeat the original sequence on the corrected build with the original tester where available. Invalidate affected evidence after edits and keep intermittent failures visible.

## Review a change

Give `change-reviewer` the base commit, stable diff including new files, authors, acceptance criteria and test results. A contributor to the change, including its tests, must decline the review. The reviewer follows [smartflow-sandbox-review-change](../../.agents/skills/smartflow-sandbox-review-change/SKILL.md), stays read-only and reports defects with locations, triggers and impact.

Send findings back to the builder. Repeat verification and independent review on the corrected diff. Record who reviewed which revision and the outcome. If an independent session is unavailable, leave review pending with a handoff. Do not publish a feature or fix while review is pending.

## Maintain this setup

Keep the name, description and instructions in `.codex/agents/` synchronized with `.agents/plugins/smartflow-sandbox/agents/`, `.gemini/agents/` and `.claude/agents/`. Only client metadata and tools should differ. Keep shared skill metadata synchronized with the Claude wrappers. Frontmatter uses one JSON-compatible YAML value per line so the dependency-free checker can read it.

Run the [source checks](../../.github/workflows/source-checks.yml) for the agent setup from the root with Python 3.11+ and Git.

```text
python tools/check_agents.py
python -B -m unittest discover -s tools -p 'test_check_agents.py'
git diff --check
```

The [checker](../../tools/check_agents.py) verifies role parity and links, tool lists for read-only roles, shared TDD and orchestration references, Claude wrappers, local links and paths. Its [tests](../../tools/test_check_agents.py) exercise broken copies in temporary directories. These checks cannot prove client discovery, test order or reviewer independence. Shell access still permits writes within the session's permissions. Use a restricted session when isolation must be enforced.

| Instruction | Location |
| --- | --- |
| Rules shared across clients | `AGENTS.md` |
| Client settings and discovery | The client configuration and its setup guide |
| Role responsibilities | The matching role definitions in all four formats |
| Coordination, delivery, TDD and review | The shared skills in `.agents/skills/` |
| C++ conventions | `docs/coding-style.md` |
