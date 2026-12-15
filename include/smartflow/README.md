# Using SmartFlow from a C++ app

These are the public headers another application includes to use SmartFlow. A **host** is the application that calls into SmartFlow. It supplies its graph and a registry of operations. It can embed the editor in a window or run the graph without an editor.

To **embed the editor**, include [`smartflow/workflowWorkspaceWidget.h`](workflowWorkspaceWidget.h) and link `SmartFlow::WorkflowWorkspaceWidget`. Fill in `WorkflowWorkspaceWidgetOptions` with a registry and starting workflow data. The [Qt host example](../../examples/qt-host/main.cpp) also supplies its own Viewer label and some context. It displays the greeting returned by its step when the editor emits `finished`.

To **run a graph without opening a window**, include [`smartflow/flow.h`](flow.h) and link `SmartFlow::Flow`. This library uses Qt Core. Register the operations the graph names, then call `validate()` to check it and `execute()` to get a run report. For repeated runs of the same graph, prepare an `ExecutionPlan` and reuse it.

## Start reading here

- [`workflowWorkspaceWidget.h`](workflowWorkspaceWidget.h) leads to the widget options and signals, including `finished`.
- [`flow.h`](flow.h) collects the headless headers so you can find the registry, graph, and validation entry points together.
- [`runner.h`](runner.h) leads to `execute()` and `ExecutionPlan`. Look at how a graph, registry, context, and cancellation flag enter a run.

[Beginner architecture guide](../../docs/architecture-for-beginners.md) · [Host integration and build commands](../../docs/integration.md) · [Flow execution](../../src/flow/execution/README.md)
