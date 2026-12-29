# SmartFlow Sandbox repository instructions

Codex/GPT, Antigravity and Claude Code share these rules. Setup: [Codex](docs/codex-setup.md), [Antigravity](docs/antigravity-setup.md), [Claude Code](docs/claude-setup.md).

## Start here

- Check `git status --short --branch` and the intended baseline. Preserve existing edits. For tasks that change the repository, follow the [task branch rules](#git-and-scope) before editing.
- Open a longer guide only when the task needs it, and search for the relevant section instead of reading it whole. Use the [README](README.md) to build, install or launch, [host integration](docs/integration.md) for public headers, the SDK or packaging, the [architecture guide](docs/architecture.md) for responsibilities and data flow, and the [verification report](docs/verification.md) to repeat or record a check.
- Work in this checkout. Launch the native `smartflow-sandbox` executable (`smartflow-sandbox.exe` on Windows) with `SMARTFLOW_TEST_DATA_DIR` for isolated experiments.
- Use the [shared workflow](docs/agents/workflow.md) for implementation and review. For work spanning dependent steps or a session handoff, keep one task record using the [handoff template](docs/agents/handoff_template.md).
- Keep the [system architecture PDF](docs/SmartFlow-Sandbox-System-Architecture.pdf) in sync with the [architecture guide](docs/architecture.md). Refresh the PDF in the same change when component responsibilities, data flows, storage, host interfaces, or its example workflow change. Record the branch and commit examined, update the affected diagrams and source links, and render every page to check readability before committing.

## Repository map

| Paths | Responsibility | Role |
| --- | --- | --- |
| `src/workspace/`, `src/applog/panel/`, `include/smartflow/workflowWorkspaceWidget.h`, `src/app/desktop/`, `src/app/demo/desktopDemo.*` | Native workspace widget, panels, interactions, workspace UI | `ui-builder` |
| `src/flow/`, `include/smartflow/` (except `include/smartflow/workflowWorkspaceWidget.h`) | Graph types, components, validation, `src/flow/execution/`, `src/flow/persistence/`, Python process bridge and [portable coordinator](docs/integration.md#external-event-loop-and-webassembly) | `domain-builder` |
| `src/applog/` (except `src/applog/panel/`) | Session files, cleanup, redaction and optional crash capture | `domain-builder` |
| `python/smartflow/`, `src/runtime/`, `src/app/runner/`, `src/app/demo/` (except `src/app/demo/desktopDemo.*`), `examples/` | Python SDK, runner, registry and host examples | `domain-builder` |
| `tests/core/`, `tests/portable.mjs`, `tests/applog*.cpp`, `tests/workspace/`, `tests/workspaceState.cpp`, `tests/test_python_host.py`, `tests/desktop.py`, `tests/fixtures/` | Focused tests and fixtures, including shared acceptance cases | Builder by default, or `tdd-engineer` for explicitly assigned files |
| `CMakeLists.txt`, `CMakePresets.json`, `cmake/`, `tests/CMakeLists.txt`, `tools/build_wasm.py`, `docs/`, agent configuration | Build, packaging, public documentation and shared setup | Primary agent |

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
| Portable coordinator or shared dispatch | Run the runner checks above, [portable-run and the WebAssembly proof](docs/verification.md#portable-scheduling) from the same revision |
| Workspace widget, workspace or interactions | Release build; `ctest --test-dir build -C Release -R '^workspace' --output-on-failure`; observe the affected journey in the native app |
| Log module | Release build and `ctest --test-dir build -C Release -R '^applog' --output-on-failure`. Include workspace checks for panel changes and enable `SMARTFLOW_CRASH_REPORTS` to test crash capture. |
| Python SDK or process bridge | Release build; `ctest --test-dir build -C Release -R '^python-host$' --output-on-failure`; include `core`/`workspace` when their paths change |
| Public API, packaging or host integration | Full CTest suite, install, installed Python checks and external Qt host verification from [integration.md](docs/integration.md) |
| Any C++ file | The [formatting check for changed lines](README.md#c-formatting), in addition to the row for the affected area |
| Agent instructions, roles, skills or checker | `python tools/agent_config/generate.py --check`, `python tools/check_agents.py`, `python -B -m unittest discover -s tools -p 'test_*.py'`, `git diff --check` |
| Other documentation | Check referenced paths, examples and commands; `git diff --check` |

Run the full CTest suite before completing an app change. Use `ctest --test-dir build -C Release --output-on-failure` on Windows or `ctest --preset linux-release` on Linux. For desktop changes, also verify the affected journey in a graphical session. Follow [verification.md](docs/verification.md#reproduce-the-checks) for installed checks and record any checks you could not run. Documentation-only agent setup changes can use the source checks.

## Project roles and skills

<!-- shared-agents:start -->
[Choose the workflow](docs/agents/workflow.md#choose-the-workflow) by impact. For a standalone documentation edit that preserves meaning, such as a README typo, the primary agent works alone. Run the applicable checks and follow the Git rules. UI copy still belongs to `ui-builder`.

Before editing for any task that changes the repository, the primary agent creates and switches to a dedicated task branch. Continue on that branch when resuming the same task. After completing the applicable verification and review, commit and push the task branch. Publish task changes to `main` only by merging the pushed task branch, following the [project Git rules](#git-and-scope) and the user's authorization.

At the end of every task, including read-only work, the primary agent runs `python -B tools/agent_usage.py --codex --task` in Codex or `python -B tools/agent_usage.py --task` in Claude Code. Include [task usage](docs/agents/workflow.md#report-task-usage) in the final reply. Show time and new input, cached input and output tokens for the primary agent and each worker, including separate launcher results. Mark missing measurements unavailable.

| Role | Assign | Codex | Antigravity | Claude Code |
| --- | --- | --- | --- | --- |
| `ui-builder` | All UI work, including copy, accessibility and interaction fixes | [.toml](.codex/agents/ui-builder.toml) | [.md](.agents/plugins/smartflow-sandbox/agents/ui-builder.md) | [.md](.claude/agents/ui-builder.md) |
| `domain-builder` | Domain logic, APIs, integrations and data storage | [.toml](.codex/agents/domain-builder.toml) | [.md](.agents/plugins/smartflow-sandbox/agents/domain-builder.md) | [.md](.claude/agents/domain-builder.md) |
| `tdd-engineer` | Shared acceptance tests, reproductions and fixtures | [.toml](.codex/agents/tdd-engineer.toml) | [.md](.agents/plugins/smartflow-sandbox/agents/tdd-engineer.md) | [.md](.claude/agents/tdd-engineer.md) |
| `domain-tester` | Read-only checks of business rules, data integrity and integrations | [.toml](.codex/read-only/domain-tester.toml) | [.md](.agents/plugins/smartflow-sandbox/agents/domain-tester.md) | [.md](.claude/agents/domain-tester.md) |
| `ui-tester` | Read-only checks of interactions, feedback and accessibility | [.toml](.codex/read-only/ui-tester.toml) | [.md](.agents/plugins/smartflow-sandbox/agents/ui-tester.md) | [.md](.claude/agents/ui-tester.md) |
| `change-reviewer` | Read-only review of an assigned diff and its evidence | [.toml](.codex/read-only/change-reviewer.toml) | [.md](.agents/plugins/smartflow-sandbox/agents/change-reviewer.md) | [.md](.claude/agents/change-reviewer.md) |

- For C++ sources and headers, [check changed lines with clang-format](tools/agent_config/README.md#format-c-code) before review. Follow the project's style and version. Keep unrelated lines, generated files and third-party code untouched.
- For every feature or bug fix, assign a builder to follow [TDD](.agents/skills/smartflow-sandbox-tdd/SKILL.md) and demonstrate the expected test failure before implementation. Require independent [review](.agents/skills/smartflow-sandbox-review-change/SKILL.md) of the final diff and test results before publication, except for a [very small fix](docs/agents/workflow.md#choose-the-workflow). Do not count a contributor's own check as a review.
- Use [delivery](.agents/skills/smartflow-sandbox-deliver-feature/SKILL.md) for focused work and [orchestration](.agents/skills/smartflow-sandbox-orchestrate/SKILL.md) for risky or dependent work, testing campaigns and handoffs. Follow the [repository map](#repository-map) for ownership and the [project instructions](docs/agents/project.md) for checks. Only the primary agent delegates, integrates, runs final validation and performs Git writes.
- Launch testers and reviewers with [read-only access](docs/agents/workflow.md#read-only-assignments). In Codex use `python -B tools/run_read_only.py --usage <role> "<assignment>"` in a separate session. Never substitute a writable agent. The primary agent runs trials requiring writes or UI control.
- Follow the [shared configuration procedure](docs/agents/workflow.md#maintain-this-setup). In projects with a release lock, run `python -B tools/agent_config/verify.py` and make shared changes in the private template. Keep role names, descriptions and instructions identical. Leave model selection to the client.
<!-- shared-agents:end -->

## Git and scope

- Before editing for any task that changes the repository, the primary agent creates and switches to a branch dedicated to that task. When resuming the same task, continue on its branch.
- After completing the applicable verification and review, commit the changes on the task branch and push that branch promptly to this repository's remote. Publish task changes to `main` only by merging the pushed task branch. This is the user's standing authorization for SmartFlow Sandbox, subject to any newer instructions or repository protections.
- Keep changes focused and preserve unrelated edits. Verify the destination remote and the commits that will be published before pushing. Do not force-push or overwrite remote work. If the merge or push cannot be completed safely, report the blocker.
- Commit one topic at a time. Keep a test with the code it covers. Put renames and formatting of code you did not otherwise change in their own commit.
- The primary agent checks the diff and whitespace before committing. After staging, inspect `git diff --cached` and run `git diff --cached --check`. These checks do not replace independent review.
- Keep build/install trees, local profiles, credentials and personal client overrides out of Git. Do not copy unrelated integrations, footage, generated output, or app-specific SmartSmash rules.
