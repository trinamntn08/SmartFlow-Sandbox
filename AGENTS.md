# SmartFlow Sandbox repository instructions

Codex/GPT, Gemini and Claude Code share these rules. Setup: [Codex](docs/codex-setup.md), [Gemini/Antigravity](docs/gemini-setup.md), [Claude Code](docs/claude-setup.md).

## Start here

- Check `git status --short --branch` and the intended baseline. Preserve existing edits. Read [README.md](README.md), [host integration](docs/integration.md), and the [verification report](docs/verification.md) for the area being changed.
- Work in this checkout. Launch the native `smartflow-sandbox` executable (`smartflow-sandbox.exe` on Windows) with `SMARTFLOW_TEST_DATA_DIR` for isolated experiments.
- Use the [shared workflow](docs/agents/workflow.md) for implementation and review. For work spanning dependent steps or a session handoff, keep one task record using the [handoff template](docs/agents/handoff_template.md).
- Keep the [system architecture PDF](docs/SmartFlow-Sandbox-System-Architecture.pdf) in sync with the [architecture guide](docs/architecture.md). Refresh the PDF in the same change when component responsibilities, data flows, storage, host interfaces, or its example workflow change. Record the branch and commit examined, update the affected diagrams and source links, and render every page to check readability before committing.

## Repository map

| Paths | Responsibility | Role |
| --- | --- | --- |
| `src/workspace/`, `include/smartflow/workflowWorkspaceWidget.h`, `src/app/desktop/`, `src/app/demo/desktopDemo.*` | Native workspace widget, panels, interactions, workspace UI | `ui-builder` |
| `src/flow/`, `include/smartflow/` (except `include/smartflow/workflowWorkspaceWidget.h`) | Graph types, components, validation, `src/flow/execution/`, `src/flow/persistence/` and Python process bridge | `domain-builder` |
| `python/smartflow/`, `src/runtime/`, `src/app/runner/`, `src/app/demo/` (except `src/app/demo/desktopDemo.*`), `examples/` | Python SDK, runner, registry and host examples | `domain-builder` |
| `tests/core.cpp`, `tests/workspace/`, `tests/workspaceState.cpp`, `tests/test_python_host.py`, `tests/desktop.py`, `tests/fixtures/` | Focused tests and fixtures, including shared acceptance cases | Builder by default, or `tdd-engineer` for explicitly assigned files |
| `CMakeLists.txt`, `CMakePresets.json`, `cmake/`, `tests/CMakeLists.txt`, `docs/`, agent configuration | Build, packaging, public documentation and shared setup | Primary agent |

The primary agent coordinates public headers, graph schemas, shared workspace widget state and build changes before splitting work. `src/workspace/ui/workspaceUi.cpp` assembles the UI and calls workspace recovery during startup. Assign ownership explicitly when UI and persistence work overlap.

## C++ coding style

Read and follow [the C++ coding style guide](docs/coding-style.md) before editing or reviewing C++ in this repository. Add new style rules there.

## Compatibility and behavior

- Use graph schema version 2 and the `stepType` field. Reject older graph versions, including when nested in a project, workspace or component. Keep the current fixtures and unknown keys round-trippable. Retain unknown step types and algorithms when loading and saving; execution must report unavailable registrations.
- Declare registered steps with typed `Step`, `Port`, `Method` and `Parameter` values. Schema 2 stores the method reference in the `algorithm` field.
- Save projects and recovery with `projectVersion` 2 and one definition per component ID and version. Continue to read version 1 projects containing schema 2 graphs. Keep standalone graphs portable by saving their definitions at graph level and resolving them into nodes in memory. Keep instance step IDs such as `instance.node` stable. Components are one level deep. See the [architecture guide](docs/architecture.md#a5-documents-and-where-they-live).
- Preserve node IDs, wiring, positions and undo/redo behavior. Rejected edits must leave the retained document intact. Preserve atomic recovery writes and stale-writer protection.
- Keep execution work off the UI thread, signal delivery on the UI thread, cancellation cooperative for native operations, and preview values distinct from settled outputs. Context affecting results belongs in cache identity.
- Python operations use trusted registry module paths and named module-level functions in a child process. Keep transport JSON-compatible and UTF-8. Imported documents must not choose arbitrary executable code.
- Keep the SDK and install tree independent of sibling checkouts. Preserve Qt widget ownership and callable lifetime rules documented in [integration.md](docs/integration.md).

## Checks

Use the native configure, build, and install steps in the README for [Windows](README.md#build-and-launch-on-windows) or [Linux](README.md#build-and-launch-on-linux). The application supports CPython 3.9+. The agent setup checker needs Python 3.11+.

On Linux, use `ctest --preset linux-release` with the same `-R` filter as the focused CTest commands below.

| Change | Minimum meaningful verification |
| --- | --- |
| Step types, graph validation or runner | Release build; `ctest --test-dir build -C Release -R '^core$' --output-on-failure` |
| Workspace widget, workspace or interactions | Release build; `ctest --test-dir build -C Release -R '^workspace' --output-on-failure`; observe the affected journey in the native app |
| Python SDK or process bridge | Release build; `ctest --test-dir build -C Release -R '^python-host$' --output-on-failure`; include `core`/`workspace` when their paths change |
| Public API, packaging or host integration | Full CTest suite, install, installed Python checks and external Qt host verification from [integration.md](docs/integration.md) |
| Agent instructions, roles, skills or checker | `python tools/agent_config/generate.py --check`, `python tools/check_agents.py`, `python -B -m unittest discover -s tools -p 'test_*.py'`, `git diff --check` |
| Other documentation | Check referenced paths, examples and commands; `git diff --check` |

Run the full CTest suite before completing an app change. Use `ctest --test-dir build -C Release --output-on-failure` on Windows or `ctest --preset linux-release` on Linux. For desktop changes, also verify the affected journey in a graphical session. Follow [verification.md](docs/verification.md#reproduce-the-checks) for installed checks and record any checks you could not run. Documentation-only agent setup changes can use the source checks.

## Project roles and skills

<!-- shared-agents:start -->
Use the [project-specific instructions](docs/agents/project.md) for role assignments, platform checks and examples.

| Role | Assign | Codex | Antigravity | Gemini CLI | Claude Code |
| --- | --- | --- | --- | --- | --- |
| `ui-builder` | All UI work, including copy, accessibility and interaction fixes | [.toml](.codex/agents/ui-builder.toml) | [.md](.agents/plugins/smartflow-sandbox/agents/ui-builder.md) | [.md](.gemini/agents/ui-builder.md) | [.md](.claude/agents/ui-builder.md) |
| `domain-builder` | Domain logic, graph execution, integrations and persistence | [.toml](.codex/agents/domain-builder.toml) | [.md](.agents/plugins/smartflow-sandbox/agents/domain-builder.md) | [.md](.gemini/agents/domain-builder.md) | [.md](.claude/agents/domain-builder.md) |
| `tdd-engineer` | Shared acceptance tests, reproductions and fixtures | [.toml](.codex/agents/tdd-engineer.toml) | [.md](.agents/plugins/smartflow-sandbox/agents/tdd-engineer.md) | [.md](.gemini/agents/tdd-engineer.md) | [.md](.claude/agents/tdd-engineer.md) |
| `graph-tester` | Read-only checks of graph execution and host boundaries | [.toml](.codex/read-only/graph-tester.toml) | [.md](.agents/plugins/smartflow-sandbox/agents/graph-tester.md) | [.md](.gemini/agents/graph-tester.md) | [.md](.claude/agents/graph-tester.md) |
| `workspace-tester` | Read-only checks of editing, feedback and workspace restore | [.toml](.codex/read-only/workspace-tester.toml) | [.md](.agents/plugins/smartflow-sandbox/agents/workspace-tester.md) | [.md](.gemini/agents/workspace-tester.md) | [.md](.claude/agents/workspace-tester.md) |
| `change-reviewer` | Read-only review of an assigned diff and its evidence | [.toml](.codex/read-only/change-reviewer.toml) | [.md](.agents/plugins/smartflow-sandbox/agents/change-reviewer.md) | [.md](.gemini/agents/change-reviewer.md) | [.md](.claude/agents/change-reviewer.md) |

- Assign all UI work to `ui-builder` and domain work to `domain-builder`. Split mixed changes by ownership. For each feature or fix, the primary agent assigns development to a builder subagent and independent review to a different `change-reviewer` subagent. Use separate sessions when needed.
- Launch both testers and the reviewer with [read-only access](docs/agents/workflow.md#read-only-assignments). In Codex use `python -B tools/run_read_only.py <role> "<assignment>"` in a separate session. Never substitute a writable agent. The primary agent runs any trials requiring writes or UI control.
- For every feature or bug fix, write or extend a test, confirm that it fails for the expected reason, make it pass, refactor and rerun it. Give the independent reviewer the failing and passing commands and results.
- Anyone who authored tests, implementation or integration changes is ineligible to review that change. If no independent reviewer is available, prepare a handoff and keep review pending. Resolve findings and obtain independent review of the final diff before publication.
- Give each worker the baseline, dependencies, exclusive files or read-only scope, acceptance criteria, compatibility requirements and checks. Only the primary agent delegates, integrates, runs final validation and performs Git writes.
- Use [exploratory testing](docs/agents/workflow.md#exploratory-testing) for risky changes. Use both testers when graph behavior and workspace interactions change together. Give testers the same stable candidate and results from separate trials.
- Keep each role's name, description and instruction body identical in all four formats. Regenerate all four definitions together from the [shared source](docs/agents/workflow.md#maintain-this-setup). Leave model selection to the client.
- Use [orchestration](.agents/skills/smartflow-sandbox-orchestrate/SKILL.md) for dependent assignments, testing campaigns and handoffs. Shared skills also cover [delivery](.agents/skills/smartflow-sandbox-deliver-feature/SKILL.md), [TDD](.agents/skills/smartflow-sandbox-tdd/SKILL.md) and [review](.agents/skills/smartflow-sandbox-review-change/SKILL.md). Claude Code uses thin wrappers in `.claude/skills/` with matching names and descriptions.
<!-- shared-agents:end -->

## Git and scope

- After completing and verifying each task that changes the repository, commit the task's changes, push them promptly to this repository's remote, and merge them into `main`. If already working on `main`, push the completed commit to `main`; no separate merge is needed. This is the user's standing authorization for SmartFlow Sandbox, subject to any newer instructions or repository protections.
- Keep changes focused and preserve unrelated edits. Verify the destination remote and the commits that will be published before pushing. Do not force-push or overwrite remote work. If the merge or push cannot be completed safely, report the blocker.
- The primary agent checks the diff and whitespace before committing. After staging, inspect `git diff --cached` and run `git diff --cached --check`. These checks do not replace independent review.
- Keep build/install trees, local profiles, credentials and personal client overrides out of Git. Do not copy unrelated integrations, footage, generated output, or app-specific SmartSmash rules.
