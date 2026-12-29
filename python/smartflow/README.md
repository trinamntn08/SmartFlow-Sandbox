# Python as a host and as a workflow step

A **Python host** is a program that asks SmartFlow to run a graph. It uses `Registry.register()` to make named functions available to the engine. When it calls `Registry.run()`, the SDK sends a JSON request to `smartflow-run` (`smartflow-run.exe` on Windows) and reads the completed report. The host can inspect outputs, step status, and errors in that report.

`Registry.run()` accepts a graph or project. For a project, pass `graph_id` to select a graph or omit it to run the active graph. Request errors raise `RuntimeError`. A failure reported by an operation appears in the returned report, so check `phase` and the node's diagnostic. Use `instance()` to embed a component definition and a copy of its exposed settings in the graph. The runner also accepts graphs with a `components` list and components referenced by ID and version. [Python host interface](../../docs/integration.md#register-and-execute-a-python-step)

A **Python worker** runs one registered step. When Flow reaches a Python operation, the C++ adapter starts a fresh worker and sends inputs, parameters and context. A generator can yield preview values or `Progress` updates and return the final value. Flow checks that final value before settling the step. On worker failure, the adapter retains up to 4 KiB of stderr or reports the exit status and code. When an exception message is too long for that, the worker adds a line with the exception type and where it was raised. [Worker bridge](../../src/flow/pythonOperation.cpp)

The two paths meet in Flow. In [python_host.py](../../examples/python_host.py), the host registers `offset()` and sends a graph to the runner. Flow runs the C++ source to get `7`, then starts a worker that calls `offset()` with amount `5`. The worker sends back `12`, and the runner includes `12` in the report to the host. The desktop Number scale demo takes the same worker path from Flow and calls [`scale()`](../../examples/scale.py) instead.

## Start reading here

- [`__init__.py`](__init__.py) shows how `Registry.register()` records the function and how `Registry.run()` launches the runner.
- [`worker.py`](worker.py) has `main()`. Follow the invocation from standard input to the Python function, then follow the return value back to standard output.
- [`pythonOperation.cpp`](../../src/flow/pythonOperation.cpp) shows how C++ starts the worker and receives previews, progress, and the return value.

[Architecture walkthrough](../../docs/architecture.md#b7-a-run-end-to-end) · [Command-line runner](../../src/app/runner/README.md) · [Runtime paths](../../src/runtime/README.md)
