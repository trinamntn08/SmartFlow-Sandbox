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
| `src/workspace/`, `src/log/panel/`, `include/smartflow/workflowWorkspaceWidget.h`, `src/app/desktop/`, `src/app/demo/desktopDemo.*` | Native workspace widget, panels, interactions, workspace UI | `developer` |
| `src/flow/`, `include/smartflow/` (except `include/smartflow/workflowWorkspaceWidget.h`) | Graph types, components, validation, `src/flow/execution/`, `src/flow/persistence/`, Python process bridge and [portable coordinator](docs/integration.md#external-event-loop-and-webassembly) | `developer` |
| `src/log/` (except `src/log/panel/`) | Session files, cleanup, redaction and optional crash capture | `developer` |
| `python/smartflow/`, `src/runtime/`, `src/app/runner/`, `src/app/demo/` (except `src/app/demo/desktopDemo.*`), `examples/` | Python SDK, runner, registry and host examples | `developer` |
| `tests/core/`, `tests/portable.mjs`, `tests/log*.cpp`, `tests/workspace/`, `tests/workspaceState.cpp`, `tests/test_python_host.py`, `tests/desktop.py`, `tests/fixtures/` | Focused tests and fixtures, including shared acceptance cases | Primary or assigned `developer` |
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
| Log module | Release build and `ctest --test-dir build -C Release -R '^log' --output-on-failure`. Include workspace checks for panel changes and enable `SMARTFLOW_CRASH_REPORTS` to test crash capture. |
| Python SDK or process bridge | Release build; `ctest --test-dir build -C Release -R '^python-host$' --output-on-failure`; include `core`/`workspace` when their paths change |
| Public API, packaging or host integration | Full CTest suite, install, installed Python checks and external Qt host verification from [integration.md](docs/integration.md) |
| Any C++ file | The [formatting check for changed lines](README.md#c-formatting), in addition to the row for the affected area |
| Agent instructions, roles, skills or checker | `python tools/agent_config/generate.py --check`, `python -B tools/agent_config/verify.py`, `python tools/check_agents.py`, `python -B -m unittest discover -s tools -p 'test_*.py'`, `git diff --check` |
| Other documentation | Check referenced paths, examples and commands; `git diff --check` |

Run the full CTest suite before completing an app change. Use `ctest --test-dir build -C Release --output-on-failure` on Windows or `ctest --preset linux-release` on Linux. For desktop changes, also verify the affected journey in a graphical session. Follow [verification.md](docs/verification.md#reproduce-the-checks) for installed checks and record any checks you could not run. Documentation-only agent setup changes can use the source checks.

## Project roles and skills

Use the [project instructions](docs/agents/project.md) for role assignments. Check C++ changes with [clang-format](tools/agent_config/README.md#format-c-code).

<!-- shared-agents:start -->
## Working rules

Work solo by default. Keep planning and reviews read-only. Before edits, the primary checks [overlap](docs/agents/workflow.md#overlapping-tasks) and [acquires a task branch](docs/agents/workflow.md#task-worktrees) via [task_worktree.py](tools/task_worktree.py). Keep one writer per worktree. Pause unfinished tasks. Release clean checkouts for reuse. Only the primary delegates, integrates, runs final [checks](#checks) and performs authorized [Git operations](#git-and-scope). Push only authorized task branches. Merging into main requires separate authorization and the pushed task branch.

- [implement](.agents/skills/smartflow-sandbox-implement/SKILL.md) features and fixes. Demonstrate the expected test failure first, then pass the same test and refactor.
- [test](.agents/skills/smartflow-sandbox-test/SKILL.md) uncertain behavior. Assign an independent read-only `tester` when important uncertainty remains after routine checks.
- [review](.agents/skills/smartflow-sandbox-review/SKILL.md) the integrated diff and evidence. Require an independent read-only `reviewer` for any risk below or when the diff exceeds five files or 200 changed lines. Exclude generated files from size counts. Otherwise reread the diff against the acceptance criteria and report no independent review.
- [orchestrate](.agents/skills/smartflow-sandbox-orchestrate/SKILL.md) dependent work, parallel assignments and handoffs. Delegate to a `developer` only when parallelism, isolation or better results outweigh briefing and integration costs.
- [explain](.agents/skills/smartflow-sandbox-explain/SKILL.md) system architecture, modules and code flows. When available, use Archify by default for local interactive diagrams. Honor text-only requests and save guides on request.

Reassess risk as work evolves. Require review regardless of size for changes to security or permissions, data storage or recovery, public contracts or file formats, concurrency or process control, module responsibilities or dependencies, agent safeguards or delegation. Include uncertain significant impacts. Never publish while required review is pending.

Use [restricted sessions](docs/agents/workflow.md#read-only-assignments) for testers and reviewers. Preserve user edits, credentials and local settings. Report checks, results and gaps. Add [usage](docs/agents/workflow.md#report-task-usage) for multi-agent work, benchmarks or on request.
<!-- shared-agents:end -->

## Git and scope

- Before editing for any task that changes the repository, the primary agent creates and switches to a branch dedicated to that task. When resuming the same task, continue on its branch.
- After completing the applicable verification and review, commit the changes on the task branch and push that branch promptly to this repository's remote. Publish task changes to `main` only by merging the pushed task branch. This is the user's standing authorization for SmartFlow Sandbox, subject to any newer instructions or repository protections.
- Keep changes focused and preserve unrelated edits. Verify the destination remote and the commits that will be published before pushing. Do not force-push or overwrite remote work. If the merge or push cannot be completed safely, report the blocker.
- Commit one topic at a time. Keep a test with the code it covers. Put renames and formatting of code you did not otherwise change in their own commit.
- The primary agent checks the diff and whitespace before committing. After staging, inspect `git diff --cached` and run `git diff --cached --check`. These checks do not replace independent review.
- Keep build/install trees, local profiles, credentials and personal client overrides out of Git. Do not copy unrelated integrations, footage, generated output, or app-specific SmartSmash rules.
