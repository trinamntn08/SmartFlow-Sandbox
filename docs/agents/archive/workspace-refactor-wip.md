# December 5 workspace refactor checkpoint

## Baseline and acceptance

The manual walkthrough started on `codex/refactorization` from `f8bca28`. This checkpoint records the source split and the walkthrough at that stage. For the current structure and completed follow-up, use the architecture guide and the December 16 record. [Current source map](../../architecture.md#b1-where-the-code-lives) · [Workspace follow-up](workspace-follow-up.md)

## Source map

| Area | Where to start |
| --- | --- |
| Desktop startup | [main.cpp](../../../src/app/desktop/main.cpp) configures the demo, recovery storage, and Viewer. It opens an optional file and applies `--use`. |
| Workspace UI | [workflowWorkspaceWidget.cpp](../../../src/workspace/ui/workflowWorkspaceWidget.cpp) creates the workspace. [WorkspaceUi](../../../src/workspace/ui/workspaceUi.h) owns the widget references and coordinates the layout, inspector, Gantt, component controls, and Use panel. |
| Workspace coordination | [workspaceState.h](../../../src/workspace/workspaceState.h) groups project, file, and run state. The [widget's signal connections](../../../src/workspace/ui/workflowWorkspaceWidget.cpp) route state updates to the UI. |
| Engine | [runner.cpp](../../../src/flow/execution/runner.cpp) runs the graph for both the Qt workspace and the command-line runner. Graph data, project data, validation, registry, and the Python bridge live in `src/flow/`. |
| SDK and conventions | Qt hosts include [workflowWorkspaceWidget.h](../../../include/smartflow/workflowWorkspaceWidget.h) and link `SmartFlow::WorkflowWorkspaceWidget`. See [host integration](../../integration.md) and [C++ coding style](../../coding-style.md). |

## Verification

See the [Windows verification report](../../verification.md) for reproduction commands and checkpoint results.

## Walkthrough checkpoint

The walkthrough reached `smartflow::execute()` in [runner.cpp](../../../src/flow/execution/runner.cpp) after following `WorkflowWorkspaceWidget::start()` into [WorkspaceExecution::begin](../../../src/workspace/workspaceExecution.cpp).

## Component preview follow-up

The runner now writes `null` placeholders for unsettled component outputs into the reports of observed runs after the first snapshot. Downstream previews can use a provisional value from an exposed component port before it settles. The core regression exercises an aliased output in sequential and parallel runs and checks the observer report and final result. [Issue #2](https://github.com/trinamntn08/SmartFlow-Sandbox/issues/2)
