# Finding Python and connecting it to Flow

Runtime starts at the executable's parent prefix and locates `python/smartflow/worker.py` there. Windows builds and installs use the private `libexec/python/python.exe`. CMake stages that interpreter with its standard library sources and bytecode. The Linux build uses a link to the interpreter selected by CMake. The Linux install finds `python3` on `PATH`. [Runtime paths](runtime.cpp) · [Windows staging rules](../../cmake/PythonRuntime.cmake) · [Windows staging script](../../cmake/package_python.py)

For **Number scale**, the [demo registration](../app/demo/demo.cpp) uses those paths to connect `multiply-python` to `scale()` in the installed example. For a Python host, `addPython()` receives the host's step type, method, module path, function name, and interpreter. It wraps each registered function in a callable Flow can use. The graph selects a registered step type and method by ID and version. The host registration supplies the Python file and function.

## Start reading here

- [`runtime.cpp`](runtime.cpp) has `prefix()`, `python()`, and `worker()` for locating files and `addPython()` for creating registered operations.
- [`demo.cpp`](../app/demo/demo.cpp) has `addNumberSteps()`, which connects the bundled paths to the number demo.
- [`pythonOperation.cpp`](../flow/pythonOperation.cpp) shows what the returned callable does when Flow actually invokes the step.

[Architecture walkthrough](../../docs/architecture.md#b7-a-run-end-to-end) · [Command-line runner](../app/runner/README.md) · [Python SDK and worker](../../python/smartflow/README.md)
