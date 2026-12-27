---
name: "smartflow-sandbox-tdd"
description: "Use test-driven development for every SmartFlow Sandbox feature and bug fix. Verify a failing test before implementation, then pass it, refactor and obtain independent review."
---

# Test-driven development in SmartFlow Sandbox

## Assign each feature or fix

The primary agent records the base commit and observable acceptance criteria. Assign a builder for each feature or bug fix and a separate `change-reviewer` using the [read-only assignment procedure](../../../docs/agents/workflow.md#read-only-assignments). No author of the tests, implementation or integration may review the change. Switching roles in the same session does not provide independent review.

Use the [repository ownership map](../../../AGENTS.md#repository-map) to split work between `ui-builder` and `domain-builder`. Each builder owns focused tests by default. For behavior spanning modules, the primary agent can give `tdd-engineer` exclusive ownership of shared test files and fixtures. Agree on a passing control and one observable outcome. Only the primary agent coordinates assignments.

If test and implementation owners differ, the test owner reports Red to the primary agent. The implementation owner waits for confirmation of that failure. After integration the test owner repeats the same case. When one builder owns both, that builder verifies Red directly. Testers follow the [exploration procedure](../../../docs/agents/workflow.md#exploratory-testing) and reviewers go directly to independent review.

## Builder cycle

Repeat for each observable behavior.

1. **Red.** Write or extend a focused test before changing production code. For a feature, assert the new outcome through the relevant entry point. For a fix, reproduce the reported failure and assert the corrected outcome. Run the test against the unchanged behavior. Record the command, test name and observed failure. Confirm it failed for the expected reason. If it passes, investigate the scenario. An unrelated build, dependency or setup failure does not count.
2. **Green.** Make the smallest change that satisfies the behavior. Rerun the same test and record the passing result. Keep the assertion meaningful. If the requirement or test was wrong, explain the correction and demonstrate the failure again.
3. **Refactor.** Simplify while keeping the test green. Rerun the focused test and affected suites. Follow the [project test guidance](../../../docs/agents/project.md#tdd-engineer) for cases that span modules.
4. **Verify.** Return the changed paths, before and after results, and remaining gaps. The primary agent integrates the changes and runs the applicable [repository checks](../../../AGENTS.md#checks), including observation on the affected platform for UI changes. Record any check that could not run and why. Never claim an unobserved result.

## Independent review

The primary agent gives the reviewer the base commit, stable integrated diff (including new files), acceptance criteria, author identities and test evidence. As the reviewer, decline if you contributed to the change. Follow the [review skill](../smartflow-sandbox-review-change/SKILL.md). Check that the tests exercise the requested behavior, the original failure explains the change, and the final implementation passes without weakening coverage. Report missing evidence explicitly.

Return findings to the builder for correction and repeat the relevant checks. Have the independent reviewer examine the updated diff. Record the reviewer identity, version reviewed, outcome and any gaps in the task response or [handoff](../../../docs/agents/handoff_template.md). If delegation is unavailable, hand off to a separate agent session. Keep review pending and leave the change unpublished until independent review is complete.
