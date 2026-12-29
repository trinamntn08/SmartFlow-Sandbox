# Using SmartFlow from a C++ app

These are the public headers another application includes to use SmartFlow. A **host** is the application that calls into SmartFlow. It supplies its graph and a registry of operations. It can embed the workspace widget in a window or run the graph without a workspace widget.

To **embed the workspace widget**, include `smartflow/workflowWorkspaceWidget.h` and link `SmartFlow::WorkflowWorkspaceWidget`. Fill in `WorkflowWorkspaceWidgetOptions` with a registry and starting workflow data. The Qt host example supplies its own Viewer label and displays a greeting on `finished`. If your host displays a saved result, also connect `lastRunInvalidated()` to clear it when a report is replaced. [Widget header](workflowWorkspaceWidget.h) · [Qt host example](../../examples/qt-host/main.cpp)

To **run a graph without opening a window**, include [`smartflow/flow.h`](flow.h) and link `SmartFlow::Flow`. This library uses Qt Core. Register the operations the graph names, then call `validate()` to check it and `execute()` to get a run report. For repeated runs of the same graph, prepare an `ExecutionPlan` and reuse it.

To **run operations in your own event loop**, link `SmartFlow::Flow` and include [`smartflow/portableRun.h`](portableRun.h). Create a fresh `smartflow::PortableRun` for each run. Resolve registrations, check settings and map names to numeric indices in your host. Declare typed ports and connections, call `compile()`, then use `next()` to claim work. Keep values in the host and serialize callbacks to the coordinator. See the [C++ example in the native test](../../tests/core/portableRun.cpp) and [equivalent WebAssembly calls](../../docs/integration.md#external-event-loop-and-webassembly).

## Start reading here

- [`workflowWorkspaceWidget.h`](workflowWorkspaceWidget.h) leads to the widget options and signals, including `finished`.
- [`flow.h`](flow.h) collects the headless headers so you can find the registry, graph, and validation entry points together.
- [`runner.h`](runner.h) leads to `execute()` and `ExecutionPlan`. Look at how a graph, registry, context, and cancellation flag enter a run.
- [`project.h`](project.h) leads to the project model, `projectForFile()`, and exact-version library usage and removal.
- [`componentStorage.h`](componentStorage.h) converts standalone graphs between portable files and in-memory definitions.

[Architecture walkthrough](../../docs/architecture.md#b7-a-run-end-to-end) · [Host integration and build commands](../../docs/integration.md) · [Flow execution](../../src/flow/execution/README.md)
