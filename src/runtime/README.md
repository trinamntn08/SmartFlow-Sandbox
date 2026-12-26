# Finding Python and connecting it to Flow

Runtime starts at the executable's parent prefix, which is the install folder above `bin` or the build tree above `Release`. It locates `libexec/python/python.exe` and `python/smartflow/worker.py` under that prefix. CMake stages the selected interpreter and its source and bytecode together when the interpreter or staging recipe changes. [Runtime paths](runtime.cpp) · [Staging rules](../../cmake/PythonRuntime.cmake) · [Staging script](../../cmake/package_python.py)

For **Number scale**, the [demo registration](../app/demo/demo.cpp) uses those paths to connect `multiply-python` to `scale()` in the installed example. For a Python host, `addPython()` receives the host's step type, method, module path, function name, and interpreter. It wraps each registered function in a callable Flow can use. The graph selects a registered step type and method by ID and version. The host registration supplies the Python file and function.

## Start reading here

- [`runtime.cpp`](runtime.cpp) has `prefix()`, `python()`, and `worker()` for locating files and `addPython()` for creating registered operations.
- [`demo.cpp`](../app/demo/demo.cpp) has `addNumberSteps()`, which connects the bundled paths to the number demo.
- [`pythonOperation.cpp`](../flow/pythonOperation.cpp) shows what the returned callable does when Flow actually invokes the step.

[Architecture walkthrough](../../docs/architecture.md#b7-a-run-end-to-end) · [Command-line runner](../app/runner/README.md) · [Python SDK and worker](../../python/smartflow/README.md)
