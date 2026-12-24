# How Flow runs a graph

Flow first turns the graph and its registrations into a plan. The plan resolves each operation, applies any parameter defaults, and records which output connects to each input. Preparing the plan runs zero steps. An unchanged graph and registry can reuse the plan on the next run.

A run starts with steps that have no upstream dependencies. In Number scale, `source` is ready first. When its C++ operation settles `7`, `scale` becomes ready and receives `7` as `inputs.number`. Sequential mode works on one step at a time. Parallel mode can run independent ready steps together when their policies and the thread budget allow it. A failed step causes dependent steps to be skipped, while independent branches can finish.

The engine reports step status, timing, and results. A step that supplies an intermediate value can show **Preview 7** in the inspector while it is still running. Once its checked final value is available, the inspector can show **complete · 21**, and downstream steps can use `21`. The [Python progress test](../../../tests/workspace/runs.cpp) exercises this with a slower scale implementation. The bundled `scale.py` returns its result directly.

The workspace also keeps a cache of settled outputs. Run Number scale twice with the same settings and you can see `reused` in the timeline. Changing just the factor lets `source` reuse `7` while `scale` computes a new result. The cache matches the step, operation versions, effective parameters, input values, output declarations, and host context. The runner snapshots context before the first observer notification. Operations, previews and cache lookups see that same context throughout the run. [Run entry point](runner.cpp)

## Start reading here

- [`executionPlan.cpp`](executionPlan.cpp) shows how the plan matches the saved graph to implementations and records dependencies.
- [`runScheduler.cpp`](runScheduler.cpp) shows how `settle()` makes a consumer ready when the last upstream dependency finishes.
- [`runnerReport.cpp`](runnerReport.cpp) combines scoped step states and projects the exposed outputs for component instances.
- [`runSession.cpp`](runSession.cpp) shows how `run()` gathers settled inputs and checks the [result cache](resultCache.cpp), and how `finish()` checks and records the output.

[Architecture walkthrough](../../../docs/architecture.md#b7-a-run-end-to-end) · [Graph model](../README.md) · [Python worker](../../../python/smartflow/README.md)
