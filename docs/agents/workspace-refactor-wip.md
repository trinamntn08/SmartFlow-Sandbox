# Workspace refactor WIP

## Baseline and acceptance

The manual refactor is on `codex/refactorization`, based on `f8bca28`. This checkpoint records the current source layout, desktop startup, and C++ SDK names for resuming the walkthrough.

## Source map

| Area | Where to start |
| --- | --- |
| Desktop startup | [main.cpp](../../src/app/desktop/main.cpp) configures the demo, recovery storage, and Viewer. It opens an optional file and applies `--use`. |
| Workspace UI | [workspaceWidget.cpp](../../src/workspace/ui/workspaceWidget.cpp) creates the workspace. Its layout, canvas, inspector, Gantt, component controls, and Use panel live beside it. |
| Workspace coordination | [workspaceState.h](../../src/workspace/workspaceState.h) groups project, run, and widget state. Editing, component commands, execution coordination, and recovery live in `src/workspace/`. |
| Engine | [runner.cpp](../../src/flow/runner.cpp) runs the graph for both the Qt workspace and the command-line runner. Graph data, project data, validation, registry, and the Python bridge live in `src/flow/`. |
| SDK and conventions | Qt hosts include [workflowWorkspaceWidget.h](../../include/smartflow/workflowWorkspaceWidget.h) and link `SmartFlow::WorkflowWorkspaceWidget`. See [host integration](../integration.md) and [C++ coding style](../coding-style.md). |

## Verification

See the [Windows verification report](../verification.md) for reproduction commands and checkpoint results.

## Resume

The walkthrough reached `smartflow::execute()` in [runner.cpp](../../src/flow/runner.cpp) after following `WorkspaceWidget::start()` into [WorkspaceExecution::begin](../../src/workspace/workspaceExecution.cpp). The checkpoint is work in progress on the refactor branch.
