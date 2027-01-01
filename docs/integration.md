# Host integration

## Embed the workspace widget in a Qt application

The [external host](../examples/qt-host/main.cpp) owns the QApplication, a QMainWindow, its input context, and a QLabel viewer. It registers a greeting step and embeds the workspace widget as its central widget. The source uses the installed public headers. Build it from the install tree:

```powershell
$qtKit = 'C:/Qt/6.11.1/msvc2022_64'
$prefix = (Resolve-Path build/install).Path
cmake -S "$prefix/examples/qt-host" -B build/host-windows -G "Visual Studio 17 2022" -A x64 "-DCMAKE_PREFIX_PATH=$prefix;$qtKit"
cmake --build build/host-windows --config Release
$env:PATH = "$prefix/bin;$env:PATH"
$env:QT_PLUGIN_PATH = "$prefix/bin"
$env:QT_QPA_PLATFORM_PLUGIN_PATH = "$prefix/bin/platforms"
$env:QT_QPA_PLATFORM = 'windows'
& .\build\host-windows\Release\embedded-flow.exe --verify
```

Omit `--verify` to interact with the host. A deployed host must provide a matching Qt runtime and platform plugin. The PowerShell session above selects the installed `bin/platforms/qwindows.dll`. If Qt lists only `windows` and fails to start, check for an inherited `QT_QPA_PLATFORM=offscreen` or plugin paths pointing to a different kit. The installed Windows example can use the Windows plugin even for `--verify`. Use the same architecture, compiler ABI, and Qt kit throughout.

On Linux, build against the installed package with the same Qt kit and compiler. In a desktop session, run:

```bash
cmake -S build/install/examples/qt-host -B build/host-linux -G Ninja -DCMAKE_PREFIX_PATH="$PWD/build/install"
cmake --build build/host-linux
./build/host-linux/embedded-flow --verify
```

Supply a custom Viewer through `WorkflowWorkspaceWidgetOptions::viewer`. When omitted, the workspace widget provides a text Viewer. **Tab** passes through the controls that your Viewer has when you supply it. Qt puts a control that you add later at the end of the Tab order, so move it with `QWidget::setTabOrder()`.

Each embedded widget has its own **Log** panel. It reads workspace issues and execution status on the UI thread, including when a host blocks the widget's public signals. History is session-local and limited to 2,000 entries. The widget leaves the host's Qt message handler untouched.

It sends the same events, with complete texts, to the Qt logging category `smartflow.workspace`, which lets warnings and errors through by default. Set `QT_LOGGING_RULES="smartflow.workspace=false"` or a category filter to silence it, or `smartflow.workspace.info=true` to get every entry. A host that ends on Qt warnings, for example with `QT_FATAL_WARNINGS`, also ends on a workspace warning unless the category is off. The text has the graph, run and node IDs, and for a failed step the diagnostic, which can contain paths and exception values.

The SDK writes no log file. If your program also uses its own copy of `src/applog`, take it from the same SmartFlow version, because the workspace library contains the panel's classes. The Log does not collect input context, previews or output values. Diagnostics can include paths and text supplied by an operation. Users can copy or export that text explicitly. Keep using `lastRun()` and the existing signals for programmatic access.

In your project, call `find_package(SmartFlow CONFIG REQUIRED)` and link to `SmartFlow::WorkflowWorkspaceWidget`. The default package request loads both libraries. To explicitly request the workspace widget, use `find_package(SmartFlow CONFIG REQUIRED COMPONENTS WorkflowWorkspaceWidget)`. This loads Flow and finds Qt Widgets and Concurrent.

To require a version, add it to the call. `find_package(SmartFlow 1.0 CONFIG REQUIRED)` accepts any later 1.x version and refuses 2.0.

If your app can run without the workspace widget, request `COMPONENTS Flow OPTIONAL_COMPONENTS WorkflowWorkspaceWidget` and check for the `SmartFlow::WorkflowWorkspaceWidget` target before linking it. Flow is available with Qt Core alone.

Headless hosts can consume the installed Flow library with Qt Core alone. Register operations in your application and call `validate` and `execute`, or prepare an `ExecutionPlan` for repeated runs of the same graph. The headless probe builds a registry and runs native callbacks against a fresh installation. [Headless probe](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/tools/measure-flow/README.md) · [Compiled graph reuse](#reuse-a-compiled-graph)

```cmake
find_package(SmartFlow CONFIG REQUIRED COMPONENTS Flow)
target_link_libraries(my_host PRIVATE SmartFlow::Flow)
```

Include the installed header that declares the API you use.

| Header | Public API |
| --- | --- |
| `smartflow/stepRegistry.h` | `Registry`, step registration, operation callbacks, and the `Step`, `Port`, `Method` and `Parameter` declarations |
| `smartflow/graphData.h` | Graph structure, and node and port lookups |
| `smartflow/validation.h` | Graph and wiring validation against a registry |
| `smartflow/workspaceData.h` | `WorkspaceData`, workspace parsing, and JSON file I/O |
| `smartflow/project.h` | `Project`, graph switching, component libraries, and saved views |
| `smartflow/component.h` | `Component`, its exposed interface, and transformations for instances |
| `smartflow/componentStorage.h` | `graphForFile` and `graphFromFile` for portable graph storage |
| `smartflow/runner.h` | `execute`, `ExecutionPlan`, `ExecutionPlanCache`, run options, result cache and observers |
| `smartflow/pythonOperation.h` | The C++ adapter for a Python operation |
| `smartflow/workflowWorkspaceWidget.h` | `WorkflowWorkspaceWidget`, its options, and Qt signals |
| `smartflow/types.h` | Shared `Object` and `Array` JSON aliases |
| `smartflow/flow.h` | Includes every headless header above |

The public entry headers for library declarations forward to files installed under `smartflow/detail/`. `flow.h` aggregates the headless headers, and `types.h` defines the shared JSON aliases. Host code includes the `smartflow/` headers listed above. Use a fresh install prefix when moving to this header layout, since installing over an earlier version leaves the removed headers in place.

Include `smartflow/workflowWorkspaceWidget.h` when embedding the widget. The SDK installs it with the package, so an external host can build without a SmartFlow source checkout.

`WorkspaceData`, `Component`, and `Project` retain their own JSON values. Graphs use `schemaVersion: 2`. Nodes store their registered step type in `stepType` and their method reference in `algorithm`. Version 1 graphs fail validation, including inside a workspace, project or component. The C++ API exposes the supported graph schema as `smartflow::graphSchemaVersion`. A `Component` may hold an unavailable or invalid definition so callers can inspect `issue()` before adding it to a project. `WorkspaceData::replace` and project mutation methods leave the current value intact if validation fails.

```cpp
#include <smartflow/project.h>

smartflow::Project project{smartflow::readFile("workflow.project.json")};
smartflow::WorkspaceData savedWorkspace{project.workspaceData()};
auto graph{savedWorkspace.graph()};
// After changing a workspace, replace the saved workspace and apply it back to the project.
project.setWorkspaceData(savedWorkspace);
smartflow::writeFile("workflow.project.json", smartflow::projectForFile(project.data()));
```

The model accessors return copies. They do not automatically update an open `WorkflowWorkspaceWidget`. Use its workspace or project methods to apply changes there.

Use `Project::removeComponentVersion(id, version)`, `WorkflowWorkspaceWidget::removeComponentVersion(id, version)` or `withoutComponentVersion(project, id, version)` to address an exact `qint64` library version. The original `int` removal functions remain available. Query `graphsUsingComponent(project, id, version)` before removal. Removing a used definition throws from the Flow APIs and returns false with a diagnostic from the widget. Updating a selected component from the library requires a higher version and compatible wired ports.

### Save projects and portable graphs

`readProject` accepts project versions 1 and 2 with schema 2 graphs. Use `projectForFile(project.data())` to write a version 2 project. The project library stores each component definition once per ID and version, and each instance refers to its definition.

For a standalone export, pass the graph to `graphForFile(graph)` before writing. Its `components` list travels with the graph, including inside workspace and diagnostic exports. `graphFromFile` resolves this list into instances. The workspace reader, validation and execution accept either graph representation. Use `componentOf`, `componentSteps` and `componentOutputs` to inspect the definition attached to a hydrated node. If the definition is missing, validation reports the component ID and version. A project can retain that reference until the definition is imported.

`readFile` and `writeFile` share a 16 MiB limit on UTF-8 JSON. The writer uses indented JSON when it fits, then tries compact JSON. If the compact form exceeds the limit, the write fails before replacing the previous file. This applies to recovery, named workflows and diagnostic exports as well as project files.

Every settled `number@1` output must be a finite JSON number. A mismatch fails the producer, identifies the port and skips dependent steps. Other branches continue. An invalid cache entry is discarded and the operation runs again. Provisional values can still be partial.

Use `Registry::addOutputValidator(type, callback)` to check a host port type. The callback receives a `const QJsonValue&` and returns an empty `QString` for success or a reason for failure. Register each type once. `hasOutputValidator` reports explicit registrations. `outputIssue` applies the built-in numeric check before any host check. The demo registers a PNG decoder for `image@1` if the host has not supplied a validator. Other types remain opaque by default.

Validators run on the coordinator thread for each declared port of a settled result, including cache hits. Keep them deterministic and safe to share across concurrent runs. A thrown exception becomes a validation error. Preview values skip these checks.

The workspace header starts with **File**, **Graph** and the **Build / Use** selector. **Graph** groups graph switching, workflows and components. On the right, **Run settings** sits beside **Run pipeline** and controls scheduling, thread count and live updates. The header displays no application name or logo. Hosts manage their own window title and icon. The standalone app keeps its window and executable icons.

Workspace widget controls inherit the surrounding font and palette. **Run pipeline** uses a teal accent that adapts to light and dark backgrounds. While a run is active or the button is disabled, it uses the host's button colors. The graph canvas uses the inherited font and palette to draw its nodes and connections, with dedicated colors for execution states.

| Public API | Responsibility |
| --- | --- |
| `Registry::add(Step)` | Register a step type and its methods before constructing the workspace widget. A `Step` has an ID, a display title, lists of input and output ports, its methods, and a positive version (default 1). A `Port` has a name, a type such as `number@1`, and `optional` for an input that can stay unwired. The canvas draws ports in the declared order and the inspector lists each output value. A second step with the same ID and version is refused, as are duplicate methods, ports or parameters, and a step or method without an ID or with a version below 1. |
| `Method` | One way to run a step: ID, title, parameters, the `run` function, an optional `preview` function and a version (default 1). A `Parameter` has a name, a label and one of four kinds: `Number{default, min, max}` (the limits are optional), `Toggle{default}`, `Text{default}` or `Json{default}`. The kind picks the inspector's editor and the check on saved values. `Execution` sets the parallel policy: `reentrant` (default false) lets the step overlap other steps, `threadLimit` (default 1) is the number of threads it may use itself, and `exclusive` lists resource names that only one running step may hold. Steps that are not reentrant never overlap each other. |
| `Invocation` | Read `inputs` by port name, `params` by setting name, and `context` for JSON supplied by the host. With one declared output, return its value. With several, return an object keyed by port name. A missing port fails the step. Check `cancelled()` during long native work and call `progress(fraction)` with a value from 0 to 1 to report how far it is; the run reports it in steps of at least one percent. `threads` is the number of threads the step may use, and `publish` and `progress` may be called from them until the operation returns. In Sequential mode such a call from another thread is delivered when the operation returns. In Sequential mode a callback runs on the execution worker. In Parallel mode each running step has its own thread, so a reentrant callback must be safe to run next to other steps. A callback must finish using the invocation before it returns. |
| `Invocation::publish` and `Method::preview` | Publish an intermediate value for inspection. A downstream method can supply a lightweight preview function that uses available inputs while the upstream step is running. It can return `QJsonValue::Undefined` to retract a preview. Final execution receives settled inputs. Previews run on the thread calling `execute` or `ExecutionPlan::run`. In Parallel mode they respect reentrancy and exclusive resources. The thread budget applies to dispatched operations, so a preview can run while every worker slot is occupied. |
| `WorkflowWorkspaceWidgetOptions` | Supply a registry, initial workflow data, named preset graphs, input context, optional autosave filename, Viewer title, and an optional Viewer widget. The workspace widget takes Qt parent ownership of the supplied widget. Omit the autosave filename for a memory-only embedded session. |
| `WorkflowWorkspaceWidget::activeGraph()`, `workspace()`, `loadDocument()` | Snapshot the active graph or its workspace, or open a graph, workspace or project. A graph or workspace replaces the active graph as one undoable edit. A project replaces every graph and clears the undo history. Structural file errors leave the current project intact. Unregistered steps retain their saved step type, method, parameters, and connections. |
| `WorkflowWorkspaceWidget::project()`, `setActiveGraph()` | Snapshot the retained project, or switch the graph being edited. `activeGraph()` and `workspace()` derive their snapshots from this project. Each graph keeps its own undo history. Switching invalidates the displayed run. |
| `addGraph()`, `removeGraph()`, `addComponent()`, `removeComponent()` | Change the project's graphs and component library. These changes are not part of a graph's undo history. A project keeps at least one graph. A refused change returns false, emits `diagnostic` and leaves the project as it was. |
| `createComponent()`, `insertComponent()`, `expandInstance()` | Replace nodes of the active graph by one instance of a new component built from `componentCandidates` rows, add a component as one instance or as its separate steps, or put an instance's steps back. Each is one undoable edit of the active graph; a created component also enters the library and stays there after undo. |
| `readProject`, `projectForFile`, `workspaceOf`, `withWorkspace`, `graphIds` | Headless project access in `smartflow/project.h`. A project has `projectVersion` 2, an `id`, `graphs`, a `components` library, and a `workspace` object with the `active` graph ID, per-graph `positions`, `selection` and `viewport`, and the shared panel layout. `readProject` also wraps a workspace or graph into a one-graph project. Unknown keys are retained. |
| `componentIssue`, `componentCandidates`, `makeComponent`, `collapsed`, `expanded`, `instanceNode` | Headless components in `smartflow/component.h`. A component packages a small graph behind chosen ports and parameters: `componentVersion` 1, an `id`, a positive `version`, a `title`, a `graph`, and the lists `inputs` and `outputs` of `{id, node, port}` and `controls` of `{id, node, param}` naming what it exposes. An exposed input is unused inside the component, and components are one level deep. An instance is a node with step type `smartflow.component` version 1, the component's ID and version in `algorithm`, and exposed control values in `params`. In memory, the node carries the definition under `component`. `componentCandidates` lists what chosen nodes could expose, `makeComponent` builds the definition, `collapsed` replaces the nodes by one instance and `expanded` puts the steps back with the control values applied. They throw `std::runtime_error` with a readable reason when the graph and the component do not fit. `Registry::add` refuses the reserved step type ID. |
| `stepOf`, `methodOf`, `isInstance`, `flattened` | The declared `Step` and `Method` of any node, or `std::nullopt` when they are unavailable. For an instance the step lists the exposed inputs and outputs with the types of the steps behind them, and the method lists the exposed controls with the default saved in the component. `validate` and `wireIssue` use them, so an instance is wired and checked like a step and counts as one node when a connection would form a cycle. `flattened` returns the graph as it runs, with a step `instance.node` for every node of an instance, and `scopes` mapping each such step to its instance. A step that is not registered here is reported as `instance / node: missing step type …` and blocks the run; the graph keeps it. |
| `withComponent`, `withoutComponent`, `withGraph`, `withoutGraph`, `viewValue`, `withViewValue` | The project's component library, its list of graphs, and extra values saved with one graph's view next to `positions`, `selection` and `viewport`. A component differing from a stored one with the same ID and version is refused. A project keeps at least one graph. |
| `start()`, `cancel()`, `setInputContext()`, `lastRun()` | Control execution and inspect its latest snapshot. The run carries its ID, input graph, phase, per-node `status`, timings, `fraction` and `reason`, `outputs` with each step's primary output, `values` with every output by port, `completed` and `total` step counts, and diagnostic messages. The primary output is the first one the step declares. A step is `waiting`, `ready`, `running`, `reused`, `complete`, `failed`, `skipped` or `cancelled`. A failed step skips the steps that depend on it; other branches finish and the run ends `failed` with their values. Until then its phase stays `running`. An instance runs as its steps: `nodes`, `outputs` and `values` list each step under `instance.node` and sum them up under the instance's own ID, where `values` holds the exposed outputs settled so far by output ID and `outputs` the first exposed one; `scopes` maps each step to its instance, and `completed` and `total` count steps. Steps inside an instance are cached one by one. Context should include the identity of external inputs that affect results. |
| `ExecutionOptions`, `setExecutionOptions()`, `setLiveUpdates()` | Choose `Sequential` or `Parallel` mode and a budget of 1 to 64 threads, in `WorkflowWorkspaceWidgetOptions::execution`, through the workspace widget or as the last argument of `execute`. Parallel mode starts every ready step that fits the budget and its policy. Changing the mode or the budget cancels the current run. With live updates on (`WorkflowWorkspaceWidgetOptions::liveUpdates`), the workspace widget runs a valid graph again 80 ms after the last change to the graph or context, once a cancelled run has ended; steps that already completed are reused from the cache. Choosing Parallel in the workspace widget starts with one thread per processor. These choices are not saved with the project. |
| `useMode()`, `setUseMode()`, `useModeChanged(bool)` | Present one component instance of the active graph as a tool with exposed controls and a chosen output. Run still executes the whole graph. Control edits share the graph's undo history; the per-graph view key `use` stores `mode` (`build` or `use`), `tool` (instance node ID) and `output` (exposed output ID). Switching graphs restores their choices. The Viewer remains visible when included in the panel layout. Build panels such as the graph, inspector and Gantt are hidden. The standalone app's `--use` flag selects Use mode after opening a file or restoring recovery. |
| Qt signals | Connect to `workspaceChanged`, `projectChanged`, `selectionChanged`, `progress`, `finished`, `lastRunInvalidated`, and `diagnostic`. `workspaceChanged` carries the active graph's workspace and `projectChanged` the whole project. Workspace widget signals arrive on the UI thread. A host viewer can extract the selected node's provisional value from the report or its settled value from `outputs`. |

`lastRunInvalidated()` tells viewers when a previously available report is cleared. At delivery, `lastRun()` is empty and the active workspace reflects the change. It also covers equal workspace or project reloads and starting a fresh run. Clear displayed values and discard pending image decoding in the receiver. A direct receiver can request a run, and its progress and completion wait for invalidation delivery to finish. Host signal blocking suppresses these public notifications. Query `lastRun()` to resynchronize a host view after unblocking the workspace widget.

`cancel()` stops a running job cooperatively and clears pending manual and Live requests, including during the Live debounce. Later graph or input edits can schedule a new run while Live updates remain enabled.

Use `setExecutionOptions()` to change scheduling and the thread budget, and `setLiveUpdates()` to control automatic runs. Changing execution options during a run cancels it and schedules a rerun when Live updates are enabled. These settings belong to the workspace widget session.

Undoing a workspace load restores the fields changed by that load. For each shared panel layout field, undo restores the prior value only if the field still matches the value written by the load. Redo applies the same check in the other direction. Removing an inactive graph preserves the active graph, its undo history and its current run.

A graph can retain endpoint annotations and unavailable registrations for inspection. The workspace widget identifies connections by node and port and refuses edits that address duplicate node IDs. Component collapse refuses a cycle involving the new instance, and expansion refuses a wire it cannot map.

For a Python method in a C++ host, include `smartflow/pythonOperation.h` and register `pythonOperation(interpreter, workerScript, moduleFile, functionName)` as the operation. The Windows install includes `libexec/python/python.exe`. The Linux install uses a system interpreter. Both install the bridge at `python/smartflow/worker.py`. The module path and entry point are supplied by the trusted host registry. Imported graphs reference a registered ID and version. Worker failures retain up to 4 KiB of diagnostic text from stderr. When stderr is empty, the report includes the worker's exit status and code.

Component execution checks the instance's step type version and method identity against the embedded definition, and checks exposed ports and controls against available inner registrations. Invalid or unavailable instances remain loadable, but block execution. Exposed control values are applied before validating the inner steps. Control candidates come from declared method parameters; unknown saved parameters remain in the component body. An instance report's `preview` is an object keyed by exposed output ID, containing only provisional ports currently available; settled ports live separately in `values`.

### Reuse a compiled graph

Include `<smartflow/runner.h>` and construct an `ExecutionPlan` for repeated runs of the same graph with the same registrations. The existing `execute(graph, registry, context, stop, ...)` call still works for a single run.

```cpp
smartflow::ExecutionPlanCache plans;
const smartflow::ExecutionPlan plan{plans.prepare(graph, registry)};
const QStringList issues{plan.diagnostics()};
if (issues.isEmpty())
{
    std::atomic_bool stop{false};
    smartflow::Cache cache;
    const smartflow::Object first{plan.run({}, stop, {}, &cache)};
    const smartflow::ExecutionOptions options{smartflow::ExecutionOptions::Parallel, 4};
    const smartflow::Object second{plan.run({{"revision", 2}}, stop, {}, &cache, options)};
}
```

Compilation checks the graph and its embedded definitions, resolves operations and defaults and records dependencies. It invokes no operation. An invalid plan retains the diagnostics and returns a failed report when run. Every run creates its own progress, previews and settled values. Context, cancellation, observer, result cache and thread budget belong to the run.

The runner snapshots JSON context before the first observer notification. Operations, previews and cache lookups use that snapshot throughout the run. Changes the observer makes to the caller's context take effect on the next run. Synchronize concurrent mutations of the caller's context with run startup.

The plan keeps its registry snapshot alive. A later registration leaves existing plans unchanged. Objects captured by reference in a callable still belong to the host and must outlive every invocation, including background jobs. Give concurrent runs independent mutable caches and stop flags. Coordinate shared host resources across runs since scheduling limits apply within one run.

If a host edits the graph between runs, keep an `ExecutionPlanCache` per coordinator. Call `plans.prepare(graph, registry)` to get an immutable plan by value. The cache keeps one entry. It reuses that entry when `plan.matches(graph, registry)` finds an equal graph and the same registration snapshot, including output validators. A copied registry initially shares that snapshot. Adding a registration or constructing a new registry with different callables requires compilation even when the descriptor text is identical. Replacing the entry leaves handles already in use valid.

Pass the graph alone to `prepare`. The workspace's selection, viewport and panel arrangement are outside that object. Inputs supplied by the host and the thread budget are run arguments. Compiling a new plan leaves any separately supplied result cache under the versioning rules below.

The graph-based `execute()` timer includes compilation. `ExecutionPlan::run()` starts its clock after preparation. The workspace widget uses the latter timing for reports and the Gantt timeline, including the first run after an edit. Measure from the run request to the finished signal to include queueing and plan preparation.

The coordinator calls the observer on the thread that started the run. An operation exception produces a failed step and skips its consumers. If the observer throws, the coordinator stops delivering reports, requests cancellation and waits for active operations before the exception reaches the host. Native operations must check `Invocation::cancelled` to make long jobs responsive.

### Result cache identity

Pass the same `Cache` to successive runs to reuse settled steps. Each entry identifies the flattened node (including its step type and method IDs and versions), effective parameters, output declaration, settled inputs and the full context. Omitting a parameter and explicitly supplying its default give the same invocation. A component uses one entry per inner step. A downstream step can still reuse its result when a changed producer returns the same inputs.

The host must bump the method version when changed code can produce different results for the same invocation. This applies to captured C++ state, changes to a Python function and changes in its dependencies. Use a new step type version for an incompatible port change. Include the revision of any external data in context, even when the path stays the same. Steps that depend on the clock, randomness or mutable state need a context value that changes with those inputs, or a fresh cache. Scheduling mode and thread allowance must not change the result.

The coordinator validates each candidate against the current registry. A failed operation, provisional value or unfinished step cannot populate the cache. Completed steps remain available after cancellation. A cache belongs to one coordinator at a time.

Flow keeps at most 256 entries. When inserting a new key at capacity it removes the lexicographically smallest hash that the current run has neither stored nor reused so far. A run with more results than that keeps its first ones. Replacing a value needs no eviction. The workspace widget runs one job at a time and adopts the finished job’s cache before starting any queued run, even if an edit has superseded its report.

## Register and execute a Python step

The [Python host example](../examples/python_host.py) registers a Python offset step, wires it to the native number source, and prints `{"offset": 12, "source": 7}`.

```powershell
$env:PYTHONPATH = (Resolve-Path build/install/python).Path
python build/install/examples/python_host.py
```

Use `smartflow.Registry(executable=None)`. The default runner is resolved relative to the installed module. Pass an explicit runner path to use another build. `register(step, [(method, function), ...])` declares a step and binds its methods to importable module-level functions. Each function receives three dictionaries: input values, parameter values including defaults, and host context. Return a JSON value, or yield provisional values from a generator and return its final value. Yield `smartflow.Progress(fraction)` to report progress instead of a value. A step module is imported by the worker, so import what it needs at module level or inside the function. Guard module-level application startup with `if __name__ == "__main__"`.

Call `run(graph, context=None, graph_id=None, parallel=False, threads=None)` to execute synchronously and receive a run dictionary. `graph` is a graph or a project. For a project, the active graph runs unless `graph_id` names another one. With `parallel=True`, steps whose method declares `"execution": {"reentrant": True}` overlap within the thread budget; each Python step still runs in its own worker process. `threads` is an integer from 1 to 64 and defaults to one per processor for a parallel run, otherwise 1. The native runner validates the entire graph and invokes every registered operation. Registered Python steps execute in a worker process using the calling Python environment. Standalone demo steps use the platform's default interpreter. Windows uses the bundled interpreter. The Linux build uses CMake's selected interpreter, and the Linux install uses `python3` on `PATH`. Worker exceptions retain the node ID and traceback. Python process startup time is part of the node's execution span. Only graph data and JSON-compatible payloads cross the process boundary.

A graph may contain component instances. `smartflow.instance(component, node_id, params=None)` copies the definition and exposed parameter values into the returned node. Later changes to the inputs or another instance leave that node's values intact. The [component project](../examples/component.project.json) wires the number source into one instance and returns 42 under the instance's ID.

A graph sent to the runner can also provide definitions in its `components` list. A project can provide them in its shared library.

Each invocation starts a new process with the selected interpreter. The private Windows CPython installation ships with a standard library ZIP containing source and matching bytecode. A Python host using its own interpreter uses that environment's standard library. The SDK, worker and registered operations are installed or supplied separately from the ZIP. [Packager](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/cmake/package_python.py) · [Worker measurements](roadmap.md#python-worker-decision)

When importing a registered `.py` step, the worker reads its source directly, including same-size edits made within one filesystem timestamp interval. Package-relative imports work in the child. If the worker already imported that module from the registered path, it keeps the existing module and its class identities. A conflicting package path raises an import error. Dependencies follow normal Python import caching. A settled cache hit skips the invocation entirely. Change the method version or supply a context revision when external code changes the result.

Python registrations now use ordered port and parameter lists. Replace descriptor objects in existing host code with the typed C++ declarations or the Python dictionaries shown here. Saved schema 2 graphs continue to use their existing fields. Only `id` is required; `version` defaults to 1 and `title` to the ID. The type of `default` decides the parameter's kind, and `min` and `max` apply to numbers. For any other kind they are ignored. A missing or unknown key is refused when the graph runs, and so is a value of the wrong type. A `version` is a whole number. To use a default, leave the key out: `None` is refused, except as the `default` of a parameter. A `threadLimit` above the run's thread budget takes the whole budget.

```python
registry.register(
    {"id": "sample.offset", "title": "Offset",
     "inputs": [{"name": "value", "type": "number@1"}],
     "outputs": [{"name": "value", "type": "number@1"}]},
    [({"id": "add", "title": "Add offset",
       "parameters": [{"name": "amount", "label": "Amount", "default": 1}],
       "execution": {"reentrant": True}}, offset)])
```

### Call the runner directly

`smartflow-run` (`smartflow-run.exe` on Windows) reads one UTF-8 JSON object from standard input with either a `graph` or a `project` object. With a project, an optional nonempty `graphId` selects which graph to run. The optional `steps` array supplies trusted host registrations whose entries contain `step` and `methods`, where each method entry is `{method, module, function}` with nonempty text for `module` and `function`, `context` and `options` are objects, and `interpreter` is a nonempty string. The runner defaults to the built-in registrations, empty context, sequential execution and the platform's default interpreter for custom Python registrations. Set `options.mode` to `"sequential"` or `"parallel"` and `options.threads` to an integer from 1 to 64. The direct runner defaults to one thread. The Python SDK chooses its own default thread budget and supplies the calling interpreter for custom registrations.

A malformed request or an error selecting a project graph reports the problem on stderr and exits with status 2. A request that reaches graph execution writes one JSON report to stdout and exits with status 0. Check the report's `phase` for graph validation and execution failures.

For example, run Number scale from PowerShell after installation. The last line prints `21`.

```powershell
$graph = Get-Content examples/number.graph.json -Raw | ConvertFrom-Json
$request = @{ graph = $graph } | ConvertTo-Json -Depth 20 -Compress
$report = $request | & .\build\install\bin\smartflow-run.exe | ConvertFrom-Json
$report.outputs.scale
```

### Run the image demo headlessly

The standalone app and `smartflow-run` register the built-in image operators. In `smartflow-run`, host registrations take precedence over demo image step types with the same ID and version. `Registry.run` accepts the installed [Image contours graph](../examples/image-contours.graph.json) and returns `values["contours"]["objects"]` for the count and `values["contours"]["image"]` for the overlay. The demo's `image@1` value is an object with `format` set to `"png"`, integer `width` and `height`, and base64 PNG `data`. Each side is limited to 1024 pixels. To supply an image in a headless run, pass that value in `context["image"]`. The sandbox source step generates the sample when no input image is supplied. C++ embedding hosts can register their own operations and Viewer through `WorkflowWorkspaceWidgetOptions`.

## Selection and file origin

Use `bool WorkflowWorkspaceWidget::selectNode(QString id)` on the UI thread
to select a unique active node and refresh the inspector. An absent or
ambiguous ID returns false. The current ID succeeds without a second change.
This preserves run results and both directions of history.
If an inspector text field has focus and contains a modified draft, switching
nodes returns false. Keep the current highlight and let the user finish the
edit before trying again.

Connect to `documentOpened(QString path, quint64 sequence)` to learn the path accepted by the
built-in Open action, including an identical reopen. Track the origin of
programmatic loads yourself. Imports, recovery, Save As, failed and cancelled
opens emit no such notification. A direct receiver may replace the document
or destroy the widget. Prefer `deleteLater()` for that: Qt still uses the control that gets the focus from a text field. Track the highest sequence per widget and ignore older deliveries when a listener can open another file. See the [host supplement](architecture.md#host-supplement--selection-and-file-origin).

When several direct listeners can reenter the widget, connect the origin
listener first and defer asset resolution to a queued callback. A nested
selection may publish its own workspaceChanged while Qt is still delivering
the outer file notification to other listeners. Re-read the active graph,
origin and sequence in the queued callback before starting work.

## External event loop and WebAssembly

`<smartflow/portableRun.h>` provides `smartflow::PortableRun` in the installed Flow library.
Use a fresh object per run. A WebAssembly instance exposes the same operations with the
`sf_` prefix and ABI version 1. It has no imports. Keep values, registered functions, string IDs
and diagnostics in the host. A host must check saved document versions, resolve registrations
and validate parameters before compiling. The portable interface does not parse Qt projects.

Follow the [build and test commands](../README.md#build-the-webassembly-coordinator) with Zig on `PATH`. Alternatively, install Zig in a local directory and pass the executable explicitly. From a Windows source checkout with Python, pip and Node available, run

```powershell
python -m pip install --only-binary=:all: --no-deps --target build/zig ziglang==0.14.1
python tools/build_wasm.py build/smartflow.wasm --zig build/zig/ziglang/zig.exe
node tests/portable.mjs build/smartflow.wasm
```

On Linux the wheel provides `build/zig/ziglang/zig`. The [native test](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/tests/core/portableRun.cpp) shows how a C++ host uses the corresponding methods on `PortableRun`.

Compile once with `WebAssembly.compile(bytes)`, then obtain a fresh
`new WebAssembly.Instance(module).exports` for every run. See the [proof](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/tests/portable.mjs).
Use the same Git commit to build the SDK and the module. Record the module digest printed by the tool.

1. Check `sf_version() === 1`. Call `sf_init(count, concurrency)` with both in 1–64. Node indices
   start at zero. Use `sf_node(index, 1)` for work that consumes no concurrency slot.
2. Declare one `sf_output(index, schema)` per node and `sf_input(index, port, schema, optional)`
   for each input. Schemas are positive integers shared across this run. Ports are numbered 0–1023,
   with at most 1024 declarations in total. Use `sf_connect(from, to, port, stream)` for each of up to
   256 wires. Flags are 0 or 1. A single required input per consumer may stream. Alternatively,
   prevalidated hosts may use only `sf_edge(from, to, optional, stream)`, without port declarations.
3. `sf_compile()` checks required inputs and cycles. `sf_order(rank)` returns a node in topological
   order or −1. `sf_ready(index)` checks dependencies. Repeatedly call `sf_next()` to claim work,
   until it returns −1. Wait for a host event if there are active jobs. A partial can release a
   consumer before its producer finishes. A blocked request is dispatched for diagnostics only.
4. Serialize events. Check `sf_progress(index)` before forwarding updates or starting actual work.
   `sf_partial(index)` accepts a preview. Call `sf_finish(index, outcome)` after the streaming
   producer settles. Use 0 for success, 1 for failure, 2 for unavailable evidence or 3 for blocked
   by a required input. Withdraw provisional descendants after failure. Optional inputs may be absent.
5. `sf_state(index)` returns waiting (0), running (1), success (2), failed (3), unavailable (4),
   blocked (5), cancelled (6) or −1 for invalid queries. `sf_cancel()` preserves settled results.
   Abort the host workers too. Discard old callbacks with their original instance. Except for
   version, state, order and dispatch, calls return 1 for acceptance or 0 for rejection.

## TypeScript and portable diagnostics

Build the [TypeScript package](../sdk/typescript/README.md) from source alongside its WASM module. The package supplies declarations, typed registration, graph checks, a streaming runner, in-memory caching and [workspace normalization](../sdk/typescript/src/workspace.ts). Keep the source and binary at the same revision. Existing ABI 1 calls remain available. These additional exports require the shared SDK revision or later.

| Function | Contract |
| --- | --- |
| `sf_max_nodes()`, `sf_max_edges()`, `sf_max_inputs()` | Limits for this build |
| `sf_propose(from,to,outputSchema,inputSchema)` | Non-mutating check of endpoint schema and reachability on draft topology loaded with `sf_edge`. The host resolves port names. |
| `sf_connect_checked(from,to,port,stream)` | Add a typed connection on success. A full compilation still checks cycles. |
| `sf_missing(node,port)` | 1 for an unconnected required declaration, otherwise 0 |
| `sf_cycle_group(node)` | Lowest index in that cyclic group or −1 for nonmembers |

The two connection calls above return 0 for success, 1 for incompatibility, 2 for an occupied port, 3 for a proposed cycle and 4 for a rejected addition. The older `sf_connect` still returns 1 for success.

## Integer settings and child processes

Set `Number{3, 1, 10, true}` for a whole number between 1 and 10. The fourth field defaults to false. Rebuild native consumers after updating the SDK. The inspector and graph execution both check values. Use `Parameter::typeIssue` for a draft type check that leaves range errors editable.

Include `<smartflow/processOperation.h>` for [runProcess](../src/flow/processOperation.h). A trusted registry provides the executable and arguments. The helper sends a compact JSON request, closes stdin and delivers stdout objects to the adapter. Interpret progress and results in that adapter, check the exit state before accepting a value and discard settlement on cancellation. Enable `windowsJob` only for Windows workers that wait for stdin before starting children. See the [Python adapter](../src/flow/pythonOperation.cpp) and [process tests](../tests/core/process.cpp).

For a worker with one final reply, use `runProcessResult`. Set the protocol's terminal key and supply diagnostics for invalid messages, updates after completion and failed exits. The helper dispatches progress and previews. A successful process returns the entire terminal object. Cancellation returns an empty object. A missing terminal, a message after it or a failed process raises an error. Python allows progress and previews in the same object as the final value. A malformed message or a second reply now fails the Python operation.

Use [Registry::draftParameterIssue](../src/flow/stepRegistry.h) for a structurally valid but unfinished graph. The default checks types of supplied values on known methods. `DraftFields::Integers` limits the check to integer settings. Missing wires, unavailable registrations and range checking remain execution concerns. For a method already selected, pass its parameter list and saved values to the free function of the same name.
