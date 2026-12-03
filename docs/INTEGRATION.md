# Host integration

## Embed the editor in a Qt application

The [external host](../examples/qt-host/main.cpp) owns the QApplication, a QMainWindow, its input context, and a QLabel viewer. It registers a greeting step and embeds the editor as its central widget. The source includes only the installed public header. Build it from the install tree:

```powershell
$qtKit = 'C:/Qt/6.11.1/msvc2022_64'
$prefix = (Resolve-Path out).Path
cmake -S "$prefix/examples/qt-host" -B build-host -G "Visual Studio 17 2022" -A x64 "-DCMAKE_PREFIX_PATH=$prefix;$qtKit"
cmake --build build-host --config Release
$env:PATH = "$prefix/bin;$env:PATH"
$env:QT_PLUGIN_PATH = "$prefix/bin"
& .\build-host\Release\embedded-flow.exe --verify
```

Omit `--verify` to interact with the host. A deployed host must provide a matching Qt runtime and platform plugin. The two environment variables above point this example at the sandbox install. Use the same architecture, compiler ABI, and Qt kit throughout.

In your project, call `find_package(SmartFlow CONFIG REQUIRED)` and link to `SmartFlow::Editor`. For headless use, link to `SmartFlow::Flow` and call `validate` and `execute`.

| Public API | Responsibility |
| --- | --- |
| `Registry::add(Step)` | Register a contract and its implementations before constructing the editor. Each contract has an ID, a positive version, a display title, named input schemas, and a named output schema. The optional `optional` array lists inputs that can be unwired. |
| `Implementation` | Bind an algorithm descriptor to its C++ callable. Each algorithm has its own ID/version/title and a `parameters` object keyed by parameter name. Each definition supplies a JSON `default`, an optional `label`, and optional numeric `min`/`max`. The inspector derives controls from these definitions. |
| `Invocation` | Read `inputs` by port name, `params` by setting name, and `context` for JSON supplied by the host. Return the value for the declared output. Check `cancelled()` during long native work. A callback runs on the execution worker and must finish using the invocation before it returns. |
| `Invocation::publish` and `Implementation::preview` | Publish an intermediate value for inspection. A downstream implementation can supply a lightweight preview function that uses available inputs while the upstream step is running. It can return `QJsonValue::Undefined` to retract a preview. Final execution receives settled inputs. |
| `EditorOptions` | Supply a registry, initial document, named preset graphs, input context, optional autosave filename, Viewer title, and optional Viewer/Results widgets. The editor takes Qt parent ownership of both supplied widgets. Omit the autosave filename for a memory-only embedded session. |
| `Editor::graph()`, `workspace()`, `loadDocument()` | Snapshot the retained version-1 graph or full workspace, or open either. Structural file errors leave the current graph intact. Unregistered steps retain their saved contract, algorithm, parameters, and connections. |
| `start()`, `cancel()`, `setInputContext()`, `lastRun()` | Control execution and inspect its latest snapshot. The run carries its ID, input graph, phase, per-node timings/status, outputs, and diagnostic messages. Context should include the identity of external inputs that affect results. |
| Qt signals | Connect to `documentChanged`, `selectionChanged`, `progress`, `finished`, and `diagnostic`. Editor signals arrive on the UI thread. A host viewer can extract the selected node's provisional value from the report or its settled value from `outputs`. |

For a Python implementation in a C++ host, include `smartflow/Python.h` and register `pythonOperation(interpreter, workerScript, moduleFile, functionName)` as the operation. For the shipped runtime, the interpreter is `libexec/python/python.exe` and the bridge script is `python/smartflow/worker.py`, both relative to the install prefix. The module path and entry point are supplied by the trusted host registry. Imported documents reference a registered ID and version.

## Register and execute a Python step

The [Python host example](../examples/python_host.py) registers a Python offset step, wires it to the native number source, and prints `{"offset": 12, "source": 7}`.

```powershell
$env:PYTHONPATH = (Resolve-Path out/python).Path
python out/examples/python_host.py
```

Use `smartflow.Registry(executable=None)`. The default runner is resolved relative to the installed module. Pass an explicit `smartflow-run.exe` path to use another build. `register(contract, [(algorithm, function), ...])` binds versioned metadata to importable module-level functions. Each function receives three dictionaries: input values, parameter values including defaults, and host context. Return a JSON value, or yield provisional values from a generator and return its final value. Guard module-level application startup with `if __name__ == "__main__"`.

Call `run(graph, context=None)` to execute synchronously and receive a run dictionary. The native runner validates the entire graph and invokes every registered operation. Registered Python steps execute in a worker process using the calling Python environment. Standalone demo steps use the bundled interpreter. Worker exceptions retain the node ID and traceback. Python process startup time is part of the node's execution span. Only graph data and JSON-compatible payloads cross the process boundary.
