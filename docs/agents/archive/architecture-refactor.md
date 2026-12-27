# Task — Refactor SmartFlow Sandbox around its existing responsibilities

This handoff records the initial source split and the checks run at that checkpoint. The later refactoring roadmap records the completed execution, workspace and packaging changes. [Current architecture](../../architecture.md) · [Refactoring closeout](../../roadmap.md#final-architecture-review)

## Baseline and acceptance

- `main` and `origin/main` started at `d19020e4889032991d74fe1732725801840eef9a`. The working tree was clean.
- Entry points traced from `src/app/desktop/main.cpp` and the installed Qt host into `Workspace widget`, and from `smartflow.Registry` through `src/app/runner/main.cpp` into `execute`. `pythonOperation` and `worker.py` already isolate process transport and trusted registration from graph data.
- Acceptance is a clearer native C++/Qt Widgets implementation, with the same public headers, CMake targets, document representations, host ownership and callback rules, and user journeys. Version-1 graph, workspace, project and embedded component data retain unknown entries. Edits preserve IDs, positions, connections, undo and rejection behavior. Recovery preserves atomic writes, legacy migration and stale-writer protection. Execution preserves policies, cancellation, progress, cache identity, and preview and settled-value semantics.

## Assessment

| Baseline evidence | Impact and planned boundary | Verification |
| --- | --- | --- |
| `src/flow/workspaceData.cpp` mixes graph/workspace parsing, project view composition and file I/O. Project helpers from `withComponent` through `withViewValue` sit at the end of `src/flow/component.cpp`, after graph transformations. | Keep project reading and mutation together. Keep embedded component definitions, transformations and expansion together. Leave the existing graph/workspace parser and atomic JSON read/write entry points in place. | Core `projects` and `components`, reference fixture round trips, workspace widget graph switching and recovery, Python project and component runs. |
| `src/flow/runner.cpp` combines `wireIssue` and `validate`, scheduler state and worker dispatch, and component report projection embedded in `execute`. Effective parameter overlay is separately implemented for previews and final invocations. | Separate registry-aware validation and component report projection from scheduling. Share the effective parameter overlay within execution. Keep the queue, policy, shutdown and state transitions together because their ordering is observable. | Core validation, scheduling, cache, failure, progress and component assertions. Workspace widget mixed runs, cancellation and previews. Python parallel worker coverage. |
| The workspace widget source (now `src/workspace/ui/workflowWorkspaceWidget.cpp`) holds the public widget façade, retained editing and history, component operations, the QtConcurrent job coordinator, and persistence. Startup recovery and named-workflow loading are in `WorkspaceWidget::State::build` in the workspace layout source (now `src/workspace/ui/workspaceLayout.cpp`), away from the lock/revision checks and workflow writes in `store` and `remember`. | Give recovery and named workflows one implementation home. Give the run lifecycle, retained edits, and component commands separate implementation files behind the existing `WorkspaceWidget::State`. Keep state composition and history together so a rejected edit stays atomic. | Workspace widget file/workflow, legacy recovery, stale-writer, undo-per-graph, live updates, superseding, teardown and component tests. Native run, edit, close and reopen. |
| The workspace layout source also owns the header, dock, file/graph menu setup, component dialog, and Use controls. `State::build` coordinates all of them inline. | Move component UI and the Use panel to focused sources. Break shell construction at its existing header and dock boundaries, preserving parentage, focus and connection order. | Workspace widget compact header, component dialog/import/export, Use controls/draft lifetime and recovery tests. Native Build/Use and component menu journeys. |

The boundaries can be expressed with private functions and translation units behind the existing interfaces. A second representation for persisted data or workspace widget state, a separate scheduler framework, and changes to the already focused Python bridge or SDK would add migration or lifetime risk without addressing these findings.

## Ownership and steps

| Step | Owner/role | Exclusive paths | Dependencies | State |
| --- | --- | --- | --- | --- |
| Separate project document operations and registry-aware validation | Primary | `src/flow/workspaceData.cpp`, `src/flow/component.cpp`, `src/flow/project.cpp`, `src/flow/validation.cpp` | Baseline assessment | Core and Python-host tests passed |
| Separate workspace widget recovery, retained edits, component commands and run lifecycle | Primary | `src/workspace/ui/workflowWorkspaceWidget.cpp`, `src/workspace/workspaceState.h`, `src/workspace/workspaceFiles.cpp`, `src/workspace/workspaceEditing.cpp`, `src/workspace/workspaceComponentCommands.cpp`, `src/workspace/workspaceExecution.cpp` | Baseline assessment | Workspace widget tests passed |
| Separate shell, component UI and Use panel | `ui-builder` | `src/workspace/ui/workspaceLayout.cpp`, `src/workspace/ui/workspace{Components,Use}.cpp`, `src/workspace/ui/widgetHelpers.h` | Private workspace widget methods | Workspace widget tests passed |
| Extract component report assembly and reuse the effective parameters overlay | Primary | `src/flow/runner.cpp`, `src/flow/runnerReport.{h,cpp}` | Validation boundary | Core, workspace widget, and Python-host tests passed |
| Integrate build and docs, review and publish | Primary | `CMakeLists.txt`, architecture, integration and this record | Implementation and verification | Release built and reviewed |

## Verification

| Command or native journey | Result | Evidence or gap |
| --- | --- | --- |
| `cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH=C:/Qt/6.11.1/msvc2022_64`, then `cmake --build build --config Release --parallel 8` | Passed | CMake 3.23.0, MSVC 19.37.32825, Qt 6.11.1 |
| `ctest --test-dir build -C Release -R '<suite>' --output-on-failure` for each of `^core$`, `^workspace$`, and `^python-host$` | Passed | Targeted suites during implementation |
| `ctest --test-dir build -C Release --output-on-failure` | 3/3 passed | 27.90 s |
| `cmake --install build --config Release --prefix "$PWD/build/architecture-refactor/install"` | Passed | Fresh prefix. Deployment warned about missing optional Direct3D compiler DLLs and unset `VCINSTALLDIR`. The install contained the MSVC runtime and Qt Windows platform plugin. |
| `python tests/test_python_host.py build/architecture-refactor/install -v`, repeated with the installed `libexec/python/python.exe` | 6/6 passed in both environments | External CPython 3.13.14 and bundled CPython 3.10.5 |
| `python build/architecture-refactor/install/examples/python_host.py` with the installed `python` directory on `PYTHONPATH` | Passed | `{"offset": 12, "source": 7}` |
| Configure and build the installed `examples/qt-host` with the installed prefix and Qt kit in `CMAKE_PREFIX_PATH` | Passed | Separate Release build in `build/architecture-refactor/host` |
| Run `build/architecture-refactor/host/Release/embedded-flow.exe --verify` with the installed runtime and plugins | Passed | Exit 0 after the embedded workspace widget returned the host greeting |
| `python tests/desktop.py <installed exe> build/architecture-refactor/desktop`, through a launcher that adds the local UI Automation packages | Passed | Fresh temporary profile. Ran to 21, zoomed to 53%, adjusted column and row dividers to 59 and 60, swapped the Viewer for the inspector, closed, reopened and ran to 21 again. |
| `python build/architecture-refactor/native_use.py <installed exe> build/architecture-refactor/native-use` | Passed | Opened the component project with `--use` and a fresh temporary profile. Tabbed from Tool to the first factor, ran to 42, rejected an invalid factor, ran to 56 with factor 4, undid and redid the edit, then relaunched to the recovered Use state and ran to 56. |
| Switch to Build and exercise the component dialog and expansion in the same native journey | Passed | Create component opened with Title focused and Steps to package accessible. Cancel preserved the recovery JSON. Expansion ran to 56 and Undo restored the instance with factor 4. |
| Select Parallel and commit Threads 4 through the installed Run settings popup in the same native journey | Passed | Execution received the initial focus. Tab moved to Threads, Escape closed the popup, and the next component run returned 56. Captures for the journey are under `build/architecture-refactor/native-use/`. |
| Read-only review against `d19020e`, `python tools/check_agents.py`, `git diff --check` | Passed | Review confirmed equivalent shell construction order, edit and file operations, snapshot ordering and queued run teardown |

## State at this checkpoint

- The workspace widget has one retained state and uses the existing document composition and history. The `SmartFlow::Flow` and `SmartFlow::WorkflowWorkspaceWidget` package exports use the same public headers and dependencies. Python registration, child-process transport and CLI interfaces stay in their existing modules.
- At this checkpoint, the scheduler state machine and worker join ordering stayed together in the runner. The component report extraction preserved the prior mutable lookup of exposed producer entries, including null entries before some producers settled. The later roadmap tracks the execution split and the report comparisons it passed. [Integrated checkpoints](../../roadmap.md#integrated-checkpoints)
- Verification covers the MSVC x64 Windows kit and the installed build on this machine. A clean-machine install and other operating systems were outside this check.
