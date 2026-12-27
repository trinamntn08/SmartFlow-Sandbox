# Requested outcome

## Baseline and acceptance

- Branch and starting commit
- Pre-existing edits and limits on changes
- Current candidate (commit plus working diff including new files), build and platform
- User-visible result and entry point
- Acceptance criteria
- Test list with the input and expected result of each case
- Public interfaces and compatibility constraints

## Ownership and steps

| Step | Owner/role | Exclusive files or read-only scope | Dependencies | State |
| --- | --- | --- | --- | --- |
| [bounded change] | [primary or role] | [paths] | [prerequisites] | [pending/in progress/verified] |

## TDD evidence for each feature or fix

| Behavior and test | Builder agent or session | Red command and expected failure observed | Green command and result after refactoring |
| --- | --- | --- | --- |
| [acceptance criterion and test name] | [identifier] | [before implementation] | [same test after implementation] |

## Verification

| Command or user journey | Result | Evidence or gap |
| --- | --- | --- |
| [applicable check] | [actual result] | [artifact or limitation] |

## Exploratory testing when applicable

- Tester, candidate, attempted cases and limits, including skipped journeys
- Browser checks, device observations and source inspection recorded separately
- Per finding, record impact and confidence, minimal steps and inputs, seed, frequency, expected and actual results
- Regression test, fix owner, corrected candidate, original tester's retest and remaining risk

## Independent review

- Authors of tests, implementation and integration changes
- Separate reviewer agent or session and revision or diff reviewed
- Findings, corrections, recheck results and remaining gaps
- Outcome (pending, changes requested or reviewed)

## Resume

- Completed changes and decisions
- Current edits and any commits
- Remaining steps or blockers
- Next concrete action
