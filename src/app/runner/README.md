# Running a workflow from the command line

`smartflow-run.exe` reads one UTF-8 JSON object from standard input. Supply either a `graph` or a `project`. For a project, optional `graphId` selects a graph and omission selects the active one. The runner validates the request, builds the registry, and calls the shared Flow engine. A run report goes to stdout with exit status 0, including reports with `phase: "failed"`. Request errors go to stderr with exit status 2. [Request fields and PowerShell example](../../../docs/integration.md#call-the-runner-directly)

If the [Python SDK](../../../python/smartflow/README.md) sends [number.graph.json](../../../examples/number.graph.json), the runner registers the bundled number steps. The engine executes the same `source` and `scale` operations as the workspace widget. The SDK receives the report and can read `run["outputs"]["scale"]` to get `21`. The runner handles the full workflow request. Flow can start a separate worker for each Python step that needs to run.

## Start reading here

- [`main.cpp`](main.cpp) shows the three steps in one invocation. It reads a request, runs the workflow, and writes the report.
- [`runnerRequest.cpp`](runnerRequest.cpp) has `readRequest()` and `validateRequest()` for transport and envelope validation, `graphFor()` for project selection, and `executeRequest()` for calling Flow.
- [`runner.cpp`](../../flow/execution/runner.cpp) shows how the public `execute()` function prepares and runs the plan.

[Architecture walkthrough](../../../docs/architecture.md#b7-a-run-end-to-end) · [Runtime paths](../../runtime/README.md) · [Flow execution](../../flow/execution/README.md)
