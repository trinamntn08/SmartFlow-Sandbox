# Running a workflow from the command line

`smartflow-run.exe` lets another program run a workflow without opening the editor. It reads a JSON request from standard input. The request supplies a graph or project, optional host registrations, context, and execution settings. With a project, the runner uses the active graph unless the request names another one. It then builds the registry, calls the shared Flow engine, and writes a JSON report to standard output.

If the [Python SDK](../../../python/smartflow/README.md) sends [number.graph.json](../../../examples/number.graph.json), the runner registers the bundled number steps. The engine executes the same `source` and `scale` operations as the editor. The SDK receives the report and can read `run["outputs"]["scale"]` to get `21`. The runner handles the full workflow request. Flow can start a separate worker for each Python step that needs to run.

## Start reading here

- [`main.cpp`](main.cpp) shows the three steps in one invocation. It reads a request, runs the workflow, and writes the report.
- [`runnerRequest.cpp`](runnerRequest.cpp) has `registryFor()` for the supplied operations, `graphFor()` for selecting a graph, and `executeRequest()` for passing them to Flow.
- [`runner.cpp`](../../flow/execution/runner.cpp) shows how the public `execute()` function prepares and runs the plan.

[Beginner architecture guide](../../../docs/architecture-for-beginners.md) · [Runtime paths](../../runtime/README.md) · [Flow execution](../../flow/execution/README.md)
