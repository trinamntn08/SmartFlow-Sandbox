# Python as a host and as a workflow step

A **Python host** is a program that asks SmartFlow to run a graph. It uses `Registry.register()` to make named functions available to the engine. When it calls `Registry.run()`, the SDK sends a JSON request to `smartflow-run.exe` and reads the completed report. The host can inspect outputs, step status, and errors in that report.

A **Python worker** runs one registered step. When Flow reaches a Python operation, the C++ adapter starts a worker process and sends inputs, parameters, and context. The worker calls the registered function and sends its return value back as JSON. If the function yields while it works, yielded values become previews and `Progress` events report how far it has got. Flow checks the returned value before recording it as the step's final output.

The two paths meet in Flow. In [python_host.py](../../examples/python_host.py), the host registers `offset()` and sends a graph to the runner. Flow runs the C++ source to get `7`, then starts a worker that calls `offset()` with amount `5`. The worker sends back `12`, and the runner includes `12` in the report to the host. The desktop Number scale demo takes the same worker path from Flow and calls [`scale()`](../../examples/scale.py) instead.

## Start reading here

- [`__init__.py`](__init__.py) shows how `Registry.register()` records the function and how `Registry.run()` launches the runner.
- [`worker.py`](worker.py) has `main()`. Follow the invocation from standard input to the Python function, then follow the return value back to standard output.
- [`pythonOperation.cpp`](../../src/flow/pythonOperation.cpp) shows how C++ starts the worker and receives previews, progress, and the return value.

[Beginner architecture guide](../../docs/architecture-for-beginners.md) · [Command-line runner](../../src/app/runner/README.md) · [Runtime paths](../../src/runtime/README.md)
