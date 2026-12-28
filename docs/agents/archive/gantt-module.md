# Task: Separate the Gantt UI module

## Baseline and acceptance

- Baseline: `main` at `41a1ff4`.
- Give the Gantt panel, timeline painting, and row updates their own module, now [workspaceGanttPanel.cpp](../../../src/workspace/ui/workspaceGanttPanel.cpp), while preserving selection, zoom, state, timing and component rows.
- Keep the Qt UI separate from the Flow core; timing still comes from existing runner reports. Preserve public APIs and document formats.

## Ownership and steps

| Step | Owner | Paths | State |
| --- | --- | --- | --- |
| Extract Gantt UI and update source navigation | Primary, following ui-builder instructions | `src/workspace/`, `CMakeLists.txt`, `docs/` | Complete |
| Verify tests and native Gantt journey | Primary | Build and isolated profile | Complete |

## Verification

- Release build and all four CTest suites passed. Workspace widget tests cover zoom and fit, row selection, component rows, progress, failures and cancellation.
- Installed desktop automation passed the run, edit, close and reopen journey. In a separate isolated profile, the Gantt displayed source and scale rows and timing bars after producing 21; zoom, fit and source selection were exercised. A capture is at `build/gantt-module-desktop/gantt.png`.
- Installation, nine installed Python host tests, external Qt host verification and both source checks passed.
