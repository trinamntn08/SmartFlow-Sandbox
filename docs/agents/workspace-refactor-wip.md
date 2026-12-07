# Workspace refactor WIP

## Baseline and acceptance

The manual refactor is on `codex/refactorization`, based on `f8bca28`. This checkpoint records the current source layout, desktop startup, and C++ SDK names for resuming the walkthrough.

## Source map

| Area | Where to start |
| --- | --- |
| Desktop startup | [main.cpp](../../src/app/desktop/main.cpp) configures the demo, recovery storage, and Viewer. It opens an optional file and applies `--use`. |
| Workspace UI | [workflowWorkspaceWidget.cpp](../../src/workspace/ui/workflowWorkspaceWidget.cpp) creates the workspace. [WorkspaceUi](../../src/workspace/ui/workspaceUi.h) owns the widget references and coordinates the layout, inspector, Gantt, component controls, and Use panel. |
| Workspace coordination | [workspaceState.h](../../src/workspace/workspaceState.h) groups project, file, and run state. Editing, component commands, execution coordination, and recovery update the UI through [WorkspaceView](../../src/workspace/workspaceView.h). |
| Engine | [runner.cpp](../../src/flow/runner.cpp) runs the graph for both the Qt workspace and the command-line runner. Graph data, project data, validation, registry, and the Python bridge live in `src/flow/`. |
| SDK and conventions | Qt hosts include [workflowWorkspaceWidget.h](../../include/smartflow/workflowWorkspaceWidget.h) and link `SmartFlow::WorkflowWorkspaceWidget`. See [host integration](../integration.md) and [C++ coding style](../coding-style.md). |

## Verification

See the [Windows verification report](../verification.md) for reproduction commands and checkpoint results.

## Resume

The walkthrough reached `smartflow::execute()` in [runner.cpp](../../src/flow/runner.cpp) after following `WorkflowWorkspaceWidget::start()` into [WorkspaceExecution::begin](../../src/workspace/workspaceExecution.cpp).

## Component preview follow-up

In an observed run, the runner inserts `null` placeholders for exposed steps with pending outputs. Downstream preview lookup checks that same values map first, so a placeholder can hide a provisional value from the step. Keep the existing observer report shape and move the placeholders out of the scheduler's values map in a separate change. Cover an observed component run whose downstream preview uses the exposed provisional port before it settles. [Issue #2](https://github.com/trinamntn08/SmartFlow-Sandbox/issues/2)
