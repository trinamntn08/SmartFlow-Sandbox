# SmartScene workflow integration

## Baseline and acceptance

The clean SmartFlow checkout started at `6228cbd` and fast-forwarded to `main` at `f5ee2b4` before edits. SmartScene's `92ec342` supplied the workflow reference. Its setup check and 11 tests passed. A second review covered `9f224af` and its 14 passing tests. That revision adds project model pins and a release prompt specific to SmartScene. SmartFlow keeps session model inheritance and a task-scoped resume prompt. This integration made no edits in SmartScene.

Keep SmartFlow's existing builder roles, test-first cycle, independent reviewer and publication rules. Add coordination, shared acceptance test ownership and separate graph and native workspace exploration. Keep the four clients aligned. Exercise valid and broken configurations without changing the app or SDK.

## Ownership and steps

| Step | Owner | Scope | Dependency |
| --- | --- | --- | --- |
| Workflow and roles | Primary | Shared instructions, client definitions, skills and setup guides | Compare the two baselines |
| Checker and regression tests | `checker_builder` | `tools/check_agents.py` and `tools/test_check_agents.py` | Agree on names, ownership and expectations |
| Integration | Primary | Source checks and discovery | Check the complete setup |
| Independent review | `change-reviewer` | Read-only integrated diff and evidence | Stable candidate |

## Test evidence

The starting SmartFlow checker passed with three roles and three skills. The builder ran `python -B -m unittest discover -s tools -p 'test_check_agents.py' -v` against disposable copies. Three of the first five tests failed as expected. The checker accepted swapped builder links, a review link pointing to delivery and an editing tool on the Claude reviewer. Intact configuration and instruction drift controls passed. Further cases exposed unchecked tester tools and a missing orchestration role reference.

After the fixes and refactoring, the same command passed all 13 cases. The source checks workflow now runs the checker tests on pull requests and pushes to `main`.

## Independent review

The separate `change-reviewer` reproduced the initial failures and found that the first integrated candidate also accepted mandatory references present only in fenced examples. With `-k only_in_example`, three new cases failed against that candidate. They covered a missing workspace tester, a redirected TDD link and a missing Claude wrapper link. The checker now excludes fenced examples from those checks. All three focused cases and all 16 tests passed after the correction.

## Verification

- `python tools/check_agents.py` found six roles across four formats and four skills with matching Claude wrappers.
- `python tools/check_cpp_headers.py` and `git diff --check` passed.
- Codex CLI 0.180.0-alpha.5.1 reported four enabled repository skills via `skills/list` with no discovery errors. With an isolated trusted profile, strict startup validation passed and `codex debug prompt-input` included the root instructions and all six role descriptions.
- Claude Code, Gemini CLI and Antigravity were unavailable on PATH. Their configuration passed static checks. Live delegation of the new roles and native application journeys were outside this setup check.
