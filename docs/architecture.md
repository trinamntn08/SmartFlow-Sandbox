# SmartFlow Sandbox: user guide, technical guide, reuse

Issue #5 was integrated on `codex/issue-5-integration` from `main` at `74f0322`. The typed registry,
build changes and guide are based on the cumulative issue attachment. The document formats
retain the versioning established by the previous integrations.
Linux support was developed on `linux-support` from `main` at `6228cbd`.
The workspace Log was integrated on `codex/log-integration` against `main` at `ffaf089`.
The desktop logging changes from [issue #9](https://github.com/trinamntn08/SmartFlow-Sandbox/issues/9) landed on `main` at `607dc0d`.
The [issue #10](https://github.com/trinamntn08/SmartFlow-Sandbox/issues/10) refactor was integrated on
`codex/issue-10-refactor-integration` against `main` at `d2f9c8c`, with the reviewed patch imported at `5236259`. [Issue #12](https://github.com/trinamntn08/SmartFlow-Sandbox/issues/12) was integrated on `codex/issue-12-review-fixes` from `7463a7a`.
This Markdown file is the source of the
[PDF](SmartFlow-Sandbox-System-Architecture.pdf).

| Part | For whom | What it answers |
|---|---|---|
| [Part A: User guide](#part-a-user-guide) | Anyone who builds, launches or uses the editor | How to build it, what the window does, how runs, components and Python steps behave |
| [Part B: Technical guide](#part-b-technical-guide) | Developers of SmartFlow Sandbox | How the code is split, how an edit and a run flow, how to add a step, how it is tested |
| [Part C: Can we reuse it in another app?](#part-c-can-we-reuse-it-in-another-app) | Architects, host application teams | The three integration routes, what transfers, the contracts a host must keep, the limits |

---

## In one minute

- **SmartFlow Sandbox is a native Qt workflow editor and engine.** A workflow is a small directed
  graph of *steps* (nodes) joined by *wires* (edges). You build it on a canvas, press **Run
  pipeline**, and read the result in the Viewer.
- **The graph names what to do, the host supplies how.** A node refers to a versioned *step type*
  (`number.scale@1`: ports and types) and a versioned *method* (`multiply-python@1`: parameters
  and code). The code comes from a *registry* the application builds. A saved graph can never choose
  the code that runs.
- **One engine, four entry points.** The library `Flow` (Qt Core only) validates, plans and runs a
  graph. The desktop app, an embedding Qt application, a headless C++ program and a Python program
  (through `smartflow-run`) all call the same `ExecutionPlan`.
- **Steps run in C++ or in Python.** A C++ step is a callable. A Python step runs a trusted
  module-level function in a fresh child process, with JSON over pipes.
- **The editor never blocks on a run.** Runs execute on a background job; progress returns to the UI
  thread; every edit cancels and invalidates the displayed run; settled results are cached and
  reused.
- **Edits are atomic and undoable.** Each accepted edit replaces the whole project value at once, is
  recorded per graph for undo, and is saved to a recovery file with protection against an older
  window overwriting a newer one.
- **Reuse:** a Qt application can embed the whole editor as one widget, or run graphs with Qt Core
  alone. Details in Part C.

The example used throughout is **Number scale**: a `source` step produces `7`, a `scale` step
multiplies it by `3` in Python, and the Viewer shows `21`.

---

# Part A: User guide

## A1. What you can do with it

| You want to | Where |
|---|---|
| Build a workflow from registered steps | Canvas: **Add node**, or right-click to place a step at the pointer |
| Wire two steps | Drag an output to an input, click output then input, or choose a source in the inspector |
| Change a step's settings or method | Select it; the inspector shows its method and parameters |
| Run the workflow and see the result | **Run pipeline**; the Viewer shows the result, the Gantt shows timings |
| Trace a failure across runs | Open **Log**, filter by run or node and choose **Details** |
| Run independent branches at once | **Run settings** → **Parallel**, **Threads** |
| Rerun automatically after each change | **Run settings** → **Live updates** |
| Keep several workflows in one file | **Graph** menu: switch, add, remove graphs of the project |
| Package steps as one reusable node | **Graph → Components → Create component…** |
| Give someone a simple form over a workflow | **Use** mode: one component's exposed controls and output |
| Try image processing | **Graph → Workflows → Image contours** |
| Run a workflow from Python or a script | `smartflow.Registry.run()`, or `smartflow-run` with a JSON request |
| Put the editor inside your own Qt app | `smartflow::WorkflowWorkspaceWidget` (Part C) |

## A2. Requirements

| Requirement | Detail |
|---|---|
| Operating system | Windows x64 and Linux. The Linux reference system is Debian 13 x86-64 |
| Compiler | C++17 with MSVC 2022 x64 on Windows or GCC on the Linux reference system |
| Build system | CMake 3.23 or newer, with Ninja for the Linux preset |
| Qt | 6.5 or newer with Core, Gui, Widgets, Concurrent and Test. Windows uses an MSVC kit. Linux uses system Qt or a compatible kit |
| Python | CPython 3.9 or newer. Windows ships a private runtime. The Linux install uses `python3` on `PATH` |
| Network | None. Editing and running need no network service |

## A3. Building and launching

On Windows:

```powershell
$qtKit = 'C:/Qt/6.11.1/msvc2022_64'
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 "-DCMAKE_PREFIX_PATH=$qtKit"
cmake --build build --config Release --parallel 8
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix "$PWD/build/install"
& .\build\install\bin\smartflow-sandbox.exe
```

Add `-DPython3_EXECUTABLE=C:/path/to/python.exe` to choose the interpreter to ship. The install
folder is self-contained (Qt runtime, MSVC runtime, private CPython, SDK, examples): copy the whole
folder to move it. Install into a fresh prefix when you change Python versions.

On Linux:

```bash
cmake --preset linux-release
cmake --build --preset linux-release
ctest --preset linux-release
cmake --install build/linux --prefix "$PWD/build/install"
./build/install/bin/smartflow-sandbox
```

The Linux install uses the available Qt and Python runtimes. See the [Linux setup instructions](../README.md#build-and-launch-on-linux) for Debian prerequisites.
The examples below use the Windows executable name. On Linux the executable is `smartflow-sandbox`.

| Command line | Effect |
|---|---|
| `smartflow-sandbox.exe` | Opens the recovered session, or Number scale the first time |
| `smartflow-sandbox.exe <file>` | Opens a graph, workspace or project JSON file |
| `smartflow-sandbox.exe --use <file>` | Same, in Use mode |
| `SMARTFLOW_TEST_DATA_DIR=<dir>` (environment) | Keeps recovery data, log files and crash reports in `<dir>` instead of the local app data folder. Use it for experiments and automation |

VS Code users select the **Windows x64 MSVC (QTDIR)** configure preset and a **Release**,
**RelWithDebInfo** or **Debug** build preset (see the [README](../README.md#build-and-debug-in-vs-code)).
The presets use the same `build` folder as the commands above.

## A4. The window

```text
+--------------------------------------------------------------------------+
| File  Graph  Build|Use     status... [Log] [Run settings] [Run pipeline]  |  header
+-------------------------------------+------------------------------------+
| Graph (canvas)                      | Viewer                             |
|   [source] --number--> [scale]      |   21                               |
|   Add node, zoom, Fit graph, undo   |                                    |
+-------------------------------------+------------------------------------+
| Gantt                               | Inspector                          |
|   source  #       complete          |   Scale number                     |
|   scale    ####   complete          |   Multiply - Python, Factor [3]    |
+-------------------------------------+------------------------------------+
| Log (optional)    Time   Level   Category   Node   Message                |
+--------------------------------------------------------------------------+
```

| Element | What it does |
|---|---|
| **File** | Open a project, workspace or graph; save the project; export the workspace; export run diagnostics |
| **Graph** | Shows the active graph; switch, add or remove graphs; **Workflows** (presets, import/export) and **Components** submenus |
| **Build / Use** | Switches between editing the graph and using one component as a tool (A7) |
| **Run pipeline** | Starts a run. While a run is active it reads **Cancel pipeline**, then **Cancelling…** |
| **Run settings** | Sequential or Parallel, the thread budget, Live updates |
| Canvas | Nodes, ports and wires. Drag to move, drag the background or use arrow keys to pan, wheel to zoom |
| Viewer | The run's main result. The application can supply its own widget (the desktop app's shows images and lets you pick an output) |
| Inspector | The selected step: method choice, parameters, input sources, and its result after a run |
| Gantt | Each step's time waiting in the ready queue and running, with progress percentages and `reused` marks. The timeline fits the run duration automatically |
| **Log** | Search and filter run events, validation messages and recovery warnings in Build and Use modes |

The dock selectors swap displays. The project saves the dock layout. **Log** opens separately below
the workspace. Closing the panel keeps recording events. **Pause** holds back new rows and **Follow**
scrolls to the latest visible event. Select **Details** for multiline diagnostics. In Build mode,
activate a step row to select the corresponding graph node or component instance in the Gantt and inspector.

**Copy** takes the selected entry. **Export** writes visible rows as UTF-8 text. Review diagnostics
for private information before sharing. **Clear** removes the entries without changing the last
run report, the graph or its undo history. Switching graphs or opening a document resets the history.

## A5. Documents and where they live

SmartFlow reads and writes plain JSON. Graphs, workspaces, projects and components each have a version field.

| Kind | Top-level key | Holds | Example |
|---|---|---|---|
| Graph | `schemaVersion: 2` | `id`, `nodes` (id, stepType, algorithm, params), `edges` (from/to node and port), optional `components[]` | [number.graph.json](../examples/number.graph.json) |
| Workspace | `workspaceVersion: 1` | One `graph` plus its view: `positions`, `selection`, `viewport`, `panels`, `column`, `row` | [number.workspace.json](../examples/number.workspace.json) |
| Project | `projectVersion: 2` | `graphs[]`, a shared component library `components[]`, and `workspace` (active graph, a view per graph, shared panel layout) | [component.project.json](../examples/component.project.json) |
| Component | `componentVersion: 1` | A small graph behind chosen `inputs`, `outputs` and `controls` | [scale-twice.component.json](../examples/scale-twice.component.json) |

Rules worth knowing:

- **Opening** a graph or workspace replaces the active graph as one undoable edit. Opening a
  project replaces every graph and starts a fresh undo history.
- **Unknown keys are kept** through load and save, except at the top level of a workspace file. The
  run reports unavailable step types and methods that a graph retains.
- **Compatibility.** Nodes store their method reference in `algorithm`. Version 1 projects with
  schema 2 graphs can still open. Version 1 graphs are refused, including inside other documents.
  Standalone graph and workspace exports keep their own component lists.
- **Limits:** a graph has 1 to 64 nodes and at most 256 edges; a run has at most 1,024 steps after
  components are expanded; a JSON file is at most 16 MiB.

The editor also keeps two files of its own, in `%LOCALAPPDATA%\SmartFlow\SmartFlow Sandbox\` (or in
`SMARTFLOW_TEST_DATA_DIR`):

| File | Content |
|---|---|
| `workspace.json` | The **recovery file**: the whole project, saved after every accepted change, plus an `autosaveRevision` |
| `workspace.json.workflows.json` | The **workflow library**: named graphs imported or exported through **Graph → Workflows** |
| `workspace.json.unreadable` | A copy of a recovery file that could not be restored, kept for you to inspect |
| `logs/` | One [log file per session](#log-files-and-crash-reports) of the desktop app, plus optional dumps and copies of the latest messages in `logs/crashes/` |

## A6. Running a workflow

Press **Run pipeline**. The editor validates the graph first; if something is wrong (a missing
registration, an unwired required input, a cycle) the header shows why and nothing runs.

A run starts with the steps that have no upstream step. When a step settles, the steps that depend
on it become ready. Each step goes through these states, shown in the Gantt and inspector:

| Status | Meaning |
|---|---|
| `waiting` | An upstream step has not settled yet |
| `ready` | All inputs are available; waiting for a free slot |
| `running` | The operation is executing. A step can publish a **preview** value and a progress fraction meanwhile |
| `complete` | The operation returned a value that passed its output checks |
| `reused` | An identical earlier invocation was found in the result cache; the operation was not called |
| `failed` | The operation threw or returned an invalid value. The reason is shown on the step |
| `skipped` | An upstream step failed. Independent branches still finish |
| `cancelled` | The run was cancelled or superseded before the step finished |

| Setting | Effect |
|---|---|
| **Sequential** (default) | One step at a time, in document order |
| **Parallel** + **Threads** (1 to 64) | Independent ready steps run together within the thread budget, if their methods allow it (B8) |
| **Live updates** | Runs again about 80 ms after the last change to the graph or input |
| **Cancel pipeline** | Stops the current run cooperatively and drops queued requests |
| **Run pipeline** after an edit | Waits until the old run has stopped, says so in the toolbar, then starts |

**The result cache.** Run Number scale twice and both steps show `reused`. Change only the factor:
`source` is reused, `scale` runs again. The cache matches the step, the step type and method
versions, the effective parameters, the input values, the output declaration and the host context.

**Any change clears the displayed run.** Editing the graph, changing the input, opening a document
or starting a new run clears the Viewer and report first, so you never read a result that belongs
to a different graph.

## A7. Components and Use mode

A **component** packages several steps as one node with chosen inputs, outputs and parameters
(called *controls*).

- **Create component…** asks for a title, the steps to include, and what to expose. Every connection
  between the chosen steps and the rest of the graph must be exposed. A selection that would create a
  cycle through the new node is refused.
- An **instance** is a node that names the component ID and version. The project saves the
  definition once in its library. The reader attaches it to nodes in memory, and a standalone
  export carries its own definitions. **Insert** adds a library component as one node or as plain
  steps; **Expand selected component** turns an instance back into its steps; **Update selected from
  library** takes a higher version when its wired ports still fit; **Edit a copy of selected…** opens
  its steps as a new graph.
- Components are **one level deep**: a component cannot contain an instance.
- **Remove from library** lists the graphs that still use a definition. Opening a conflicting
  definition assigns it a new ID and shows the mapping in the banner. A missing definition blocks a
  run until the component is imported.
- At run time an instance runs as its inner steps. In
  [component.project.json](../examples/component.project.json), `tool.first` multiplies 7 by 3 in
  C++, `tool.second` multiplies 21 by 2 in Python, and the report gives `42` under `tool`.

**Use mode** turns the active graph into a simple tool: choose a **Tool** (an instance), edit its
exposed controls, choose an **Output**, and run. The whole graph still runs, including steps that
feed the tool. Undo and redo apply to control edits. The mode, tool and output are saved per graph.

## A8. Python steps and the command-line runner

Python appears in two roles.

| Role | Who starts it | What happens |
|---|---|---|
| **Python step** (worker) | The engine, when it reaches a step implemented in Python | A fresh `python.exe` process imports the registered module, calls the function, returns JSON |
| **Python host** | Your Python program | `smartflow.Registry.run()` sends the graph to `smartflow-run` and returns the report |

A Python step function takes three dictionaries and returns a JSON value:

```python
def scale(inputs, params, context):
    return inputs["number"] * params["factor"]
```

A generator can `yield` preview values or `smartflow.Progress(fraction)` and `return` the final
value. Anything the function prints goes to stderr; stdout is reserved for the protocol.

A Python host registers functions and runs a graph ([python_host.py](../examples/python_host.py)):

```python
from smartflow import Registry
registry = Registry()
registry.register(step_type, [(method, offset)])  # offset is a module-level function
run = registry.run(graph)                            # or registry.run(project, graph_id="...")
assert run["phase"] == "complete" and run["outputs"]["offset"] == 12
```

The runner can also be called directly. It reads one JSON request on stdin and writes one report on
stdout:

```powershell
$graph = Get-Content examples/number.graph.json -Raw | ConvertFrom-Json
$request = @{ graph = $graph } | ConvertTo-Json -Depth 20 -Compress
$report = $request | & .\build\install\bin\smartflow-run.exe | ConvertFrom-Json
$report.outputs.scale   # 21
```

| Request field | Meaning |
|---|---|
| `graph` or `project` | Exactly one. With a project, optional `graphId` picks a graph, else the active one runs |
| `steps` | Trusted Python registrations: `{step, methods: [{method, module, function}]}` |
| `context` | An object every operation receives |
| `options` | `{mode: "sequential" or "parallel", threads: 1..64}` |
| `interpreter` | The Python to use for registered steps (the SDK passes its own interpreter) |

Exit status 0 means a report was written, **including a report with `phase: "failed"`**. Exit status
2 means the request itself was invalid; the reason is on stderr.

## A9. What the editor refuses, and why

The rule: **a refused edit leaves the document exactly as it was** and says why in the header.

| Situation | Refusal |
|---|---|
| A wire between incompatible port types | The wire is not created; the type mismatch is named |
| A wire that would close a loop | *"This connection would form a cycle through …"* |
| A second wire into the same input | *"Multiple connections into …"* |
| Adding a 65th step | *"The graph already has 64 nodes."* |
| Deleting the last step | Ignored: a graph keeps at least one node |
| An edit addressing a node ID that appears twice | Refused: the editor cannot know which node is meant |
| A component selection that would form a cycle, or leaves a connection unexposed | Refused at **Create component…** |
| Expanding an instance whose exposed wires cannot be mapped back | Refused |
| Running a graph with a missing step type or method, an unwired required input, an invalid parameter | The run does not start; the header lists the problem |
| Opening a file over 16 MiB, or with an invalid structure | The file is not opened; the current document stays |

## A10. Security and trust

- **A document cannot choose code.** A graph names a step type and method by ID and version. Only
  the registry (C++ code, or the `steps` of a runner request built by a trusted host) maps them to
  callables or to Python module paths and function names.
- **Python steps run in isolated child processes**, started with `-I` (isolated mode: no user site,
  no `PYTHON*` environment variables), one process per invocation. A crash or a hang affects one
  step; cancellation kills the process.
- **Only JSON crosses process boundaries**, encoded as UTF-8. Non-finite numbers are refused.
- **No network.** Nothing listens on a port. The runner talks over its own stdin and stdout. Log
  files and crash reports stay on the computer.
- **Logs hide common secrets.** The home folder, passwords, tokens and similar values are replaced
  before a line is written when their format is recognized. Review logs before sharing them. A crash dump is a copy of parts of the memory and can contain your data,
  so look at who gets it before you share one.
- **The recovery file is local** and written atomically. Another editor window cannot silently
  overwrite a newer save (B10).

## A11. Troubleshooting

| Symptom | Cause and fix |
|---|---|
| **Run pipeline** is disabled, the header shows an issue | The graph does not validate. Read the issue: missing registration, unwired input, invalid parameter |
| A step shows `failed` with a Python traceback | Choose **Log**, filter to **Error**, select the failed step and open **Details**. The step reports up to the last 4 KiB of stderr, from the start of a line. If the last line of an exception is longer than that, the step reports the exception type and the file and line where it was raised, without the message. For other output without a complete line that fits, the diagnostic says the line was omitted |
| A step fails with *"Python worker crashed (exit code …)"* | The process died without writing to stderr. Run the function by hand with the same inputs |
| *"Python worker returned an invalid response."* | Something other than the protocol reached the worker's stdout, for example a C extension writing directly to file descriptor 1 |
| A changed Python function still gives the old result | The result was `reused` from the cache. Bump the method version or put a revision in the context |
| *"Another window saved a newer project. Use Save project to keep this copy."* | Two editor windows share a recovery file. Save this window's project to a file of your own |
| *"Could not restore the last workspace…"* at startup | The recovery file was unreadable. A copy was kept as `workspace.json.unreadable` |
| Parallel mode runs steps one at a time | Their methods are not declared `reentrant`, or share an `exclusive` name, or the thread budget is used up |
| A Python step is slow to start | Each invocation starts a fresh process: about 80 ms with the precompiled bundled runtime |
| The app closed without a message | Look in the `logs` folder ([A5](#a5-documents-and-where-they-live)). The `.jsonl` file of that session has its events. If the `.tail` file with the same name is still there, it has the last lines. On Windows builds with crash reports enabled, `logs/crashes/reports` may have a dump, which Visual Studio opens together with the symbol file (`smartflow-sandbox.pdb`) of the same build |

---

# Part B: Technical guide

## B1. Where the code lives

```text
include/smartflow/                  public headers: one-line forwards to smartflow/detail/<name>.h
├─ flow.h                           includes every headless header (for hosts, not for production code)
├─ types.h                          Object = QJsonObject, Array = QJsonArray
└─ stepRegistry.h, graphData.h, validation.h, component.h, componentStorage.h, runner.h, pythonOperation.h,
   workspaceData.h, project.h, workflowWorkspaceWidget.h

src/flow/                           library Flow (Qt Core only)
├─ stepRegistry.{h,cpp}             Registry, Step, Port, Method, Parameter, Invocation, Operation
├─ stepRegistration.{h,cpp}         the step and method a node uses, and its checked parameters
├─ graphTypes.h, graphView.{h,cpp}  NodeId, PortEndpoint, GraphEdge; GraphView, GraphConnections
├─ graphData.{h,cpp}                public helpers: endpoint(), findNode(), structureIssue()
├─ validation.{h,cpp}               validate(), wireIssue(); graphValidation.h: validateGraph()
├─ component.{h,cpp}                Component; collapsed(), expanded(), flattened()
├─ componentDefinition.{h,cpp}      checks a definition, finds its interface rows, applies control values
├─ componentStorage.{h,cpp}         attaches definitions when reading graphs, writes portable graph files
├─ componentStorageInternal.h       the parts of it that project files share
├─ graphFlattening.{h,cpp}          FlattenedGraph: instances replaced by their steps, step IDs, scopes
├─ pythonOperation.{h,cpp}          the C++ side of the Python bridge (QProcess)
├─ internal.{h,cpp}                 shared helpers: fail(), referenceKey(), settledOutputPorts()
├─ execution/
│  ├─ runner.{h,cpp}                execute(), ExecutionPlan, ExecutionPlanCache, ExecutionOptions
│  ├─ executionPlan.{h,cpp}         ExecutionPlan::Data: CompiledStep list, dependencies
│  ├─ runSession.{h,cpp}            RunSession: one run's coordinator loop
│  ├─ runScheduler.{h,cpp}          readiness, thread budget, reentrancy and exclusive resources
│  ├─ runWorkers.{h,cpp}            operation threads and the event queue back to the coordinator
│  ├─ runPreviews.{h,cpp}           provisional values and preview propagation
│  ├─ resultCache.{h,cpp}           settled-result cache keyed by invocation identity
│  ├─ runStatus.{h,cpp}             StepStatus and RunPhase, and their texts in the report
│  └─ runnerReport.{h,cpp}          the run report; InstanceSummary: a component's combined status
└─ persistence/
   ├─ workspaceData.{h,cpp}         WorkspaceData, readWorkspace(), readFile(), writeFile()
   ├─ project.{h,cpp}               Project, readProject(), with…/without… project transforms
   ├─ projectView.h                 keys, limits and defaults of the saved view
   ├─ jsonFile.{h,cpp}              bounded file read, JSON parse
   └─ componentLibrary.{h,cpp}      library reconciliation, conflict IDs and exact-version removal

src/workspace/                      editor state, Qt Core + Concurrent
├─ workspaceState.{h,cpp}           WorkspaceState: owns everything below, startup order, change signals
├─ workspaceEditing.{h,cpp}         every edit: prepare → accept → publish
├─ graphEdits.{h,cpp}               plain functions that return an edited graph: replace, remove, connect
├─ workspaceView.h                  the saved view fields: selection, positions, viewport
├─ cardGeometry.{h,cpp}             card sizes, port positions and free places, in graph coordinates
├─ workspaceHistory.{h,cpp}         per-graph undo and redo
├─ workspaceExecution.{h,cpp}       run jobs, cancellation, Live updates, displayed report
├─ workspaceLog.{h,cpp}             bounded table of run events and workspace issues
├─ workspaceRecovery.{h,cpp}        recovery file: restore, atomic store, stale-writer check
├─ workspaceWorkflowLibrary.{h,cpp} named workflows file
├─ workspaceFiles.{h,cpp}           open, import, export, save project
├─ workspaceComponentCommands.{h,cpp} create, insert, expand, update components
├─ workspaceChanges.h               WorkspaceChange flags: what a publication changed
├─ workspaceHelpers.{h,cpp}         small shared helpers
└─ ui/                              Qt Widgets
   ├─ workflowWorkspaceWidget.{h,cpp} the public widget; owns WorkspaceState and WorkspaceUi
   ├─ workspaceUi.{h,cpp}           WorkspaceUi: assembles the parts, tells each one what changed
   ├─ workspaceToolbar.{h,cpp}      File and Graph menus, mode, run button and status
   ├─ toolbarControls.h             the toolbar buttons and the status text that paint themselves
   ├─ workspaceBannerWidget.{h,cpp} validation issues and recovery warnings below the header
   ├─ workspaceLogWidget.{h,cpp}    Log filters, details, navigation, copy and export
   ├─ workspaceFileDialogs.{h,cpp}  asks for the paths of files to open, import, export and save
   ├─ workspaceDock.{h,cpp}         panel arrangement, selectors, dividers
   ├─ workspaceRunSettings.{h,cpp}  Sequential/Parallel, threads, Live popup
   ├─ workspaceGraphPanel.{h,cpp}   step chooser, undo and redo, the canvas, zoom tools
   ├─ canvasWidget.{h,cpp}          paints the graph; mouse gestures and keyboard focus
   ├─ canvasScene.{h,cpp}           where cards, ports and wires are; what is under a point
   ├─ workspaceInspectorPanel.{h,cpp} the selected step: method, parameters, inputs, run result
   ├─ parameterForm.{h,cpp}         ParameterForm: one field per parameter (inspector, Use mode)
   ├─ workspaceViewerPanel.{h,cpp}  the host's Viewer or the default Viewer
   ├─ workspaceGanttPanel.{h,cpp}   execution Gantt
   ├─ workspaceComponentsMenu.{h,cpp} Components menu
   ├─ componentDialog.{h,cpp}       Create component dialog
   ├─ workspaceUsePanel.{h,cpp}     Use mode panel
   ├─ displayText.{h,cpp}           titles, values and counts as the panels write them
   ├─ layoutMetrics.h               margins, spacing and control height the panels share
   ├─ hostSafe.h                    keeps a control alive when a host closes the editor in its answer
   └─ widgetHelpers.h               small shared pieces: rows, labels, buttons, messages

src/applog/                         log module, knows nothing about SmartFlow (own README)
├─ session.{h,cpp}                  Session: Qt message handler, structured events, observer
├─ event.{h,cpp}                    one event and its JSON line
├─ redaction.{h,cpp}                hides the home folder and secrets, shortens long text
├─ logWriter.{h,cpp}                bounded queue and the thread that writes the session files
├─ logTail.{h,cpp}                  the last lines in a memory-mapped file, readable after a crash
├─ logCleanup.{h,cpp}               file names; removes old sessions, never a running one
├─ crash/crashCapture.{h,cpp}       crash dumps from a separate program (sentry-native, Crashpad)
└─ panel/                           logModel: bounded event table (Qt Core); logPanelWidget: Log panel

src/runtime/runtime.{h,cpp}         install paths (python.exe, worker.py); addPython() registrations
src/app/demo/                       Number scale and Image contours registrations, desktop factory
src/app/desktop/                    smartflow-sandbox: startup, options, log files, image Viewer
src/app/runner/                     smartflow-run: request → execute → report
python/smartflow/                   SDK (__init__.py: Registry, Progress, instance) and worker.py

CMakeLists.txt                      settings, dependencies, SDK and application targets, install rules
CMakePresets.json                   configure, build and test presets for VS Code
cmake/PythonRuntime.cmake           when and how the private Python runtime is staged
cmake/package_python.py             the staging script
cmake/SmartFlowConfig.cmake.in      what find_package(SmartFlow) loads in a host

tests/CMakeLists.txt                test programs and CTest registration
tests/core/                         core: Flow, headless; one file per area
tests/applog.cpp                    applog: log files, tail, cleanup, redaction
tests/applogPanel.cpp               applog-panel: the Log panel without SmartFlow
tests/applogCrash.cpp               applog-crash: crashes on purpose and reads the dumps (Windows)
tests/workspaceState.cpp            workspace-state: the state layer alone, without widgets
tests/workspace/                    workspace: editor and widgets, offscreen Qt;
                                    one file per area, support.{h,cpp} shared by all
tests/test_python_host.py           python-host: SDK, runner, worker
tests/desktop.py                    installed native desktop checks (manual run)
tools/check_boundaries.py           layer rules and SDK exports (CTest: boundaries)
tools/check_cpp_headers.py          header naming and include rules (CTest: cpp-headers)
tools/measure-*/                    performance probes for Flow, workspace and Python
```

How the layers depend on each other. Arrows point to what is used; `tools/check_boundaries.py`
fails the build when a production `#include` breaks these rules.

```mermaid
flowchart TB
    subgraph hosts["Entry points"]
        Desktop["smartflow-sandbox<br/>src/app/desktop"]
        Runner["smartflow-run<br/>src/app/runner"]
        QtHost["Embedding Qt app"]
        CppHost["Headless C++ app"]
        PyHost["Python host<br/>python/smartflow"]
    end
    subgraph widget["WorkflowWorkspaceWidget"]
        UI["WorkspaceUi, canvas,<br/>inspector, Gantt, dock"]
        Panel["WorkspaceLogWidget<br/>filters and details"]
        Log["WorkspaceLog<br/>Qt Core table model"]
        State["state: WorkspaceState<br/>editing, history, execution,<br/>recovery (Qt Core + Concurrent)"]
    end
    subgraph flow["Flow (Qt Core only)"]
        Model["model: Typed registry, graph views,<br/>validation, components"]
        Exec["execution: ExecutionPlan,<br/>RunSession, scheduler, cache"]
        Persist["persistence: WorkspaceData,<br/>Project, component library and JSON files"]
        Adapter["adapter: pythonOperation"]
    end
    Demo["demo + runtime<br/>registrations, install paths"]
    Worker["worker.py<br/>child process"]

    Desktop --> UI
    Desktop --> Demo
    QtHost --> UI
    UI --> State
    UI --> Panel
    Panel --> Log
    Log --> State
    State --> Exec
    State --> Persist
    State --> Model
    Exec --> Model
    Persist --> Model
    Adapter --> Model
    Runner --> Exec
    Runner --> Persist
    Runner --> Demo
    CppHost --> Exec
    PyHost -- "JSON on stdin/stdout" --> Runner
    Demo --> Adapter
    Adapter -- "QProcess, JSON lines" --> Worker
```

| Layer (`check_boundaries.py`) | May include | Qt modules allowed |
|---|---|---|
| model (`src/flow/*`) | nothing else | Core |
| persistence, execution, adapter | model | Core |
| state (`src/workspace/*`) | model, persistence, execution, logModel | Core, Concurrent |
| ui (`src/workspace/ui/*`) | model, persistence, execution, state, logModel, logPanel | Core, Gui, Widgets, Concurrent |
| runtime | model, adapter | Core |
| demo | model, adapter, runtime | Core, Gui |
| runner | model, persistence, execution, runtime, demo | Core, Gui |
| desktop | model, persistence, execution, ui, runtime, demo, log, logCrash | all |
| log (`src/applog/*`) | nothing else | Core |
| logCrash (`src/applog/crash/*`) | log | Core |
| logModel (`src/applog/panel/logModel.*`) | log | Core |
| logPanel (`src/applog/panel/*`) | log, logModel | Core, Gui, Widgets |

State and UI code must reach Flow through its public `smartflow/…` headers (`check_boundaries.py`
allows four private ones). Production code may not include the aggregate `smartflow/flow.h`. The SDK must export
exactly two targets, `Flow` and `WorkflowWorkspaceWidget`.

## B2. Build targets and the SDK layout

The [root build file](../CMakeLists.txt) orders settings, dependencies, logging, the SDK, the application,
tests and installation. The [test build file](../tests/CMakeLists.txt) defines the tests. The
[Python staging module](../cmake/PythonRuntime.cmake) prepares the Windows bundled runtime.

| CMake target | Kind | Contains | Links |
|---|---|---|---|
| `Flow` | static, **exported** | `src/flow/**` | Qt6::Core |
| `AppLog` | static, private | `src/applog/*` | Qt Core |
| `AppLogCrash` | static, private, optional | `src/applog/crash/*` | Qt Core, sentry-native |
| `AppLogModelObjects`, `AppLogPanelObjects` | object libraries, private | `src/applog/panel/*` | Qt Core, Qt Widgets |
| `WorkspaceStateObjects` | object library, private | `src/workspace/*.cpp` | Flow, Qt Core, Concurrent |
| `WorkflowWorkspaceWidget` | static, **exported** | the state and Log panel objects + `src/workspace/ui/*` | Flow, Qt Widgets, Concurrent |
| `Runtime` | static, private | install paths, `addPython()` | Flow |
| `Demo` | static, private | Number and image registrations | Flow, Qt Gui, Runtime |
| `DesktopWidgets` | static, private | options, log files, image Viewer and preview | WorkflowWorkspaceWidget, AppLog, optional AppLogCrash, Demo, Concurrent |
| `smartflow-sandbox` | executable | desktop startup | DesktopWidgets, Demo, Runtime |
| `smartflow-run` | executable | runner | Demo, Runtime |
| `python-runtime` | Windows custom target | stages the private CPython into `libexec/python` | |

**Headers live next to their sources.** Each public header in `include/smartflow/` is a one-line
forward to `<smartflow/detail/NAME.h>`. In the build tree, CMake generates `detail/NAME.h` as an
include of the real `src/…/NAME.h`; at install, it copies the real header into
`include/smartflow/detail/`. The installed SDK therefore needs no source checkout.

**The private Python runtime.** `cmake/package_python.py` copies the chosen interpreter into
`libexec/python`, with a standard library ZIP that holds both sources and matching bytecode
(precompiled: fresh-worker start fell from about 330 ms to about 80 ms). The Windows build stages it again when
the script, the interpreter file, or the interpreter's path or version changes. On Linux the build tree
links to the interpreter selected by CMake and the installed binary finds `python3` on `PATH`.

**The package.** `find_package(SmartFlow CONFIG COMPONENTS Flow)` needs only Qt Core;
`COMPONENTS WorkflowWorkspaceWidget` also finds Qt Widgets and Concurrent. With no component list,
both targets are loaded. A host can also ask for a version: `find_package(SmartFlow 1.0 CONFIG)` accepts
any 1.x and refuses 2.0. Raise the major version in `project()` when a change to the public headers
breaks hosts. In the build tree, alias targets give both libraries the same `SmartFlow::` names.

**The installed runtimes.** On Windows, `windeployqt` copies the Debug or Release Qt DLLs that match the installed
program, and CMake adds the MSVC runtime. On Linux, Qt's libraries and platform plugins come from the installed Qt kit.

**Crash reports.** The desktop app saves session logs and the latest messages in every build. Crash dumps are off by default. Setting `-DSMARTFLOW_CRASH_REPORTS=ON` downloads
sentry-native 0.17.8 (9 MB, checked against a fixed hash) and builds `crashpad_handler`, which is installed next to
the app. For an offline build with crash dumps, unpack the archive and pass its folder with
`-DFETCHCONTENT_SOURCE_DIR_SENTRY_NATIVE=<folder>`.

**Symbols.** MSVC Release builds with crash reports contain debug information, so that a crash dump shows the right function names. Keep
`smartflow-sandbox.pdb` from the build folder for every version you give to others. The install leaves it out. This also increases the size of the SDK libraries.

**Warnings.** MSVC builds use `/W4`. Warnings do not stop the build, and hosts do not receive
the setting.

## B3. Startup and lifecycle

```text
smartflow-sandbox [--use] [file]
└─ main()                                                          src/app/desktop/main.cpp
   ├─ QApplication, initializeDesktop()               app name, organisation, icon
   ├─ parseDesktopOptions()                           ◄── file, --use, SMARTFLOW_TEST_DATA_DIR
   │                                                     → autosaveFile = <data dir>/workspace.json
   ├─ DesktopLogging(<data dir>/logs)                 session and optional crash capture
   └─ launchDesktop(options, demo::createDesktopWorkspace)         desktopApplication.cpp
      ├─ createDesktopWorkspace(autosaveFile)                      src/app/demo/desktopDemo.cpp
      │  ├─ addNumberSteps(registry), addImageSteps(registry)      ◄── the registry is built once
      │  ├─ initialWorkflowData = examples/number.workspace.json
      │  ├─ presets: "Number scale", "Image contours"
      │  ├─ viewer = new ImageViewerWidget(registry)               (deleted if never adopted)
      │  └─ new WorkflowWorkspaceWidget(options)                   src/workspace/ui/workflowWorkspaceWidget.cpp
      │     ├─ Private{ WorkspaceState(startup) }                  src/workspace/workspaceState.cpp
      │     │  ├─ ProjectState(initial data)        ◄── readProject(): graph | workspace | project
      │     │  └─ WorkspaceLog subscribes to workspace issues and run changes
      │     ├─ issues = state.restore()             ◄── a readable recovery file replaces the initial data;
      │     │                                           the workflow library is loaded beside it
      │     ├─ WorkspaceUi(state, widget, viewerTitle)
      │     ├─ connect state signals → host signals and WorkspaceUi refreshers
      │     ├─ ui.build()                            ◄── header, panels, canvas, Gantt, hidden Log
      │     └─ state.viewsReady(issues)                              src/workspace/workspaceState.cpp
      │        ├─ recovery.enableWrites()           ◄── no write can happen before the restore
      │        ├─ workspaceUpdated(Document), then the validation issue
      │        ├─ any recovery or library warning
      │        └─ execution.startInitialLiveRun()   only when Live updates start on
      ├─ editor.loadDocument(readFile(file))        when a file was given: one undoable edit
      ├─ editor.setUseMode(true)                    when --use
      ├─ attachViewer(editor)                       Viewer subscribes to progress / finished / invalidated
      └─ editor.show(); QApplication::exec()
```

A startup exception (an unreadable example file, for instance) shows a message box and exits with 1.

Shutdown is ordered by member declaration in `WorkflowWorkspaceWidget::Private`: the view is
declared first so it is destroyed **after** the state. `~WorkspaceExecution` blocks the job's
signals, requests a stop and waits for the worker, so no callback can reach a destroyed widget.

## B4. The model: registry, step types, methods

A **graph** names steps; the **registry** says what they are. The registry is built by the
application, never read from a document.

```cpp
struct Invocation {                       // what an operation receives
  Object inputs;                          // {port: settled value}
  Object params;                          // saved params with method defaults applied
  Object context;                         // the host's input, the same for the whole run
  std::function<bool()> cancelled;        // poll it in long operations
  std::function<void(QJsonValue)> publish;// a provisional (preview) value
  std::function<void(double)> progress;   // completed fraction, 0..1
  int threads{1};                         // threads this invocation may use itself
};
using Operation = std::function<QJsonValue(const Invocation&)>;

struct Port { QString name; QString type; bool optional{false}; };  // type: "number@1"

struct Number { double defaultValue; std::optional<double> min, max; };
struct Toggle { bool defaultValue; };
struct Text   { QString defaultValue; };
struct Json   { QJsonValue defaultValue; };                          // a list, an object or null
using ParameterKind = std::variant<Number, Toggle, Text, Json>;      // exactly one of the four

struct Parameter { QString name; QString label; ParameterKind kind; };
struct Execution { bool reentrant{false}; int threadLimit{1}; QStringList exclusive; };

struct Method {                                                      // one way to run a step
  QString id, title;  QList<Parameter> parameters;
  Operation run, preview;  Execution execution;  qint64 version{1};
};
struct Step {                                                        // a kind of node
  QString id, title;  QList<Port> inputs, outputs;
  QList<Method> methods;  qint64 version{1};
};

class Registry {
 public:
  void add(Step step);                                               // key: step type id@version
  const Step* step(Object ref) const;
  const Method* method(const Step* step, Object ref) const;
  void addOutputValidator(QString type, OutputValidator validator);  // e.g. "image@1"
  ...
};
```

`number.scale` in `src/app/demo/demo.cpp` shows each part:

| Part | What it declares | Example (`number.scale`) |
|---|---|---|
| `Step` | ID, title, input and output ports, methods, version | One input and one output, both `{"number", "number@1"}` |
| `Method` | ID, title, parameters, the function to run, an optional preview function, version | `multiply-python` and `multiply-native`, both version 1 |
| `Parameter` | Name, label and one of the four kinds. The kind sets the default, the inspector's editor and the check | `{"factor", "Factor", Number{3}}` |
| `Execution` | How the method may overlap others in a parallel run | `reentrant: true` |

One step type can have several methods: Number scale offers `multiply-python` and
`multiply-native`, so the inspector can swap the method without touching the wires.

**Outputs.** With one output, a method returns that output's value. With several, it returns an
object keyed by port name. The first declared output is the primary one: it stands for the step in
the run's `outputs`.

`Registry::add` refuses a second step with the same ID and version, two methods of a step with the
same ID and version, ports or parameters that share a name, and a step or method without an ID or
with a version below 1. Python hosts send the same
declaration as JSON; `runtime::addPython()` turns it into a `Step`, and the JSON type of a default
picks the parameter kind. It also refuses a method without a module or function name.

Two parts of the engine read this model:

- [Registration resolution](../src/flow/stepRegistration.cpp) finds the step and method of a node, applies defaults and checks
  saved parameter values.
- `src/flow/graphView.*` gives a typed view of a graph without copying away its JSON: `NodeView`,
  `GraphEdge`, `GraphConnections` (adjacency, reachability, strongly connected components).

Identities are **exact**: `VersionedReference{id, qint64 version}` compares both. A higher version
is a different method.

**Settled outputs are checked.** When an operation returns, `settledOutputPorts()` requires every
declared port and checks it against its type (`number@1` must be a finite number; a type with a
registered `OutputValidator`, such as `image@1`, runs the validator). A value that fails the check
fails the step and is never cached.

## B5. Validation

Two entry points, `src/flow/validation.cpp`:

| Function | Called by | Checks |
|---|---|---|
| `wireIssue(graph, registry, from, to)` | The canvas and inspector, before creating a wire | Port types match; the new wire does not reach back to its source |
| `validate(graph, registry)` | The editor before a run (cached per graph), `WorkspaceData::issues()`, the plan compiler | Everything below |

`validate` reports every problem it finds, not only the first:

| Problem | Message (abridged) |
|---|---|
| Structure: version, IDs, array sizes (1..64 nodes, ≤256 edges) | *"A graph needs 1–64 nodes and at most 256 edges."* |
| Two nodes with one ID | *"Duplicate node ID …"* |
| Unregistered step type or method | *"… missing step type number.scale@2"* |
| A component instance whose method does not match its embedded definition | *"component method does not match its embedded definition."* |
| Exposed component ports or controls that refer to missing inner steps | *"component inputs … refers to missing …"* |
| An unconnected required input | *"… connect input number."* |
| A parameter out of bounds or of the wrong type | *"… invalid factor."* |
| Two wires into one input, a type mismatch, a cycle | *"Multiple connections into …"*, *"…would form a cycle through …"* |
| Too many steps once components are flattened | *"The graph runs N steps; at most 1024 are supported."* |

The editor keeps the last `(graph, issues)` pair in `WorkspaceExecution::validated`, so moving a
node or changing the selection (which does not change the graph object) does not revalidate.

## B6. An edit, end to end

The user changes `scale`'s factor from 3 to 4 in the inspector. `◄──` marks what matters.

```text
Inspector field commits 4                                         src/workspace/ui/parameterForm.cpp
└─ WorkspaceEditing::updateNode(node)                             src/workspace/workspaceEditing.cpp
   ├─ ambiguousNodeIssue(graph, {id})        ◄── a duplicated ID refuses the edit
   ├─ graph_edits::replaceNode(graph, node)                       src/workspace/graphEdits.cpp
   └─ editGraph(graph, positions, selection)
      └─ applyEdit(nextWorkspace)            ◄── one undo step; applyView() is for selection, viewport, panels
         ├─ prepareWorkspace(next)          → withWorkspace(project, next)      src/flow/persistence/project.cpp
         │                                    ◄── throws on an invalid result: refuse(), nothing changed
         └─ acceptWorkspace(prepared)
            ├─ history.record(previous, next, GraphEdit)                  workspaceHistory.cpp
            ├─ graph changed → execution.invalidate()                     workspaceExecution.cpp
            │  ├─ ++generation; stop flag set on the running job
            │  ├─ displayed report cleared
            │  └─ Live on → run scheduled in 80 ms
            └─ publish(next, Edit)
               ├─ changes = changedViews(old, new)  → WorkspaceChange::Document
               ├─ projectData = next                ◄── one value, the workspace is derived from it
               ├─ emit workspaceUpdated(changes)    → WorkspaceUi::refresh(changes)   (direct call)
               ├─ reportValidation()                        → issuesChanged(), and diagnostic() for the host
               ├─ storeRecovery() → recovery.store(project) ◄── synchronous, atomic, stale-writer check
               ├─ execution.announceRunInvalidation()       → lastRunInvalidated()
               └─ emit workspaceChanged / projectChanged / selectionChanged (only what changed)
```

Design points visible in this tree:

- **Prepare, then commit.** Every edit builds the complete next project first. Only when it is valid
  does `publish` swap it in. A refused edit leaves nothing half-applied.
- **One value, not many fields.** The document is one JSON object, the project. The workspace of the
  active graph is derived from it. Undo stores which fields changed; the canvas, inspector and dock
  read the current value. There is no second model to keep in sync.
- **Targeted refresh.** `WorkspaceChange` flags (`Document`, `Selection`, `Canvas`, `Panels`,
  `ComponentLibrary`, `UseView`, `GraphList`) let `WorkspaceUi::refresh` redraw only what changed: a
  selection change repaints the canvas and shows the node in the inspector. Of the menus, it only
  refreshes **Components**.
- **Reentrancy guards.** A host slot connected directly to a signal can make another edit, or even
  delete the editor. `publish` holds a `QPointer` to the state and revision counters
  (`documentRevision`, `workspaceRevision`, `selectionRevision`), so a newer nested publication takes
  over the save and the notifications it changed, and nothing runs on a destroyed object.

## B7. A run, end to end

The user presses **Run pipeline** on Number scale.

```text
Click "Run pipeline"                                              src/workspace/ui/workspaceToolbar.cpp
└─ the run button's handler                  ◄── a host calls WorkflowWorkspaceWidget::start() instead
   └─ WorkspaceExecution::start() → begin(RunMode::Manual)        src/workspace/workspaceExecution.cpp
      ├─ validationIssues(graph)             ◄── issues are shown in the header; no run
      ├─ a cancelled job still finishing? → remember the request, return (it starts afterwards)
      ├─ token = ++generation                ◄── identifies this run's callbacks
      ├─ snapshot registry, context, options, caches (plan cache + result cache)
      ├─ status = Running; report cleared; emit runStateChanged      button → "Cancel pipeline"
      ├─ announceRunInvalidation() → lastRunInvalidated()             Viewer clears the old result
      └─ QtConcurrent::run(…)                ◄── leaves the UI thread
         ├─ plans.prepare(graph, registry)                            src/flow/execution/executionPlan.cpp
         │  ├─ matches(): same graph JSON and same registry snapshot → reuse the compiled plan
         │  └─ else ExecutionPlan::Data(graph, registry)
         │     ├─ validateGraph() + flatten components               src/flow/validation.cpp
         │     └─ one CompiledStep per step: its Step and Method, params, sources, consumers
         └─ plan.run(context, stop, observer, &results, options)    src/flow/execution/runner.cpp
            └─ RunSession::run()                                    src/flow/execution/runSession.cpp
               ├─ RunScheduler: source ready (no producers), scale waiting      runScheduler.cpp
               ├─ source: ResultCache::lookup(step, inputs {})     ◄── hit → "reused", no call
               │          miss → RunWorkers::start → C++ lambda returns 7       runWorkers.cpp
               ├─ finish(source): settledOutputPorts() ✓ → report.settle → cache.store
               │                  scheduler.settle → scale ready
               ├─ scale: inputs {number: 7} → pythonOperation()                 src/flow/pythonOperation.cpp
               │  └─ python.exe -I -X utf8 -u worker.py examples/scale.py scale
               │     stdin  {"inputs":{"number":7},"params":{"factor":3},"context":{}}
               │     stdout {"value": 21}
               ├─ finish(scale) → report.settle
               └─ report.finish() → {phase: "complete", outputs: {source: 7, scale: 21}, …}
            observer(snapshot) at each change
            └─ QMetaObject::invokeMethod(watcher, …, Qt::QueuedConnection)  ◄── back to the UI thread
   … UI thread: publishProgress(token, snapshot)
      ├─ token ≠ generation → dropped (an edit superseded this run)
      ├─ displayedReport = snapshot → runProgressChanged → WorkspaceLog records step transitions
      └─ WorkspaceUi::refreshProgress() updates the panels, then the host receives progress()
   … watcher finished → finish(token, caches)
      ├─ caches = job's caches                ◄── kept even when the run was superseded
      ├─ token ≠ generation → start any queued request, return
      ├─ displayedReport = report → runStateChanged → WorkspaceLog records completion
      └─ Viewer shows 21 and the host receives finished(report)
```

The engine call is a plain function of its inputs: a graph, a registry, a context, a stop flag, an
observer, an optional cache and options. Everything about *which* run is current lives in the
workspace, not in Flow.

## B8. The execution engine in detail

### Plan

`ExecutionPlan` is an immutable, shareable compilation of `(graph, registry)`. Building it
validates, flattens components, resolves each step's `Step` and `Method`, applies parameter defaults,
and records for each step its input `sources`, its distinct `producers` and its `consumers`. It
invokes no operation. A plan keeps its own copy of the registry, so later registrations do not
affect it. `matches()` compares the graph JSON and checks that the registry's maps are **shared**
with the plan's copy (Qt implicit sharing): equal declarations with different callables still
recompile. `ExecutionPlanCache` keeps one plan.

### Coordinator, scheduler, workers

```text
RunSession (the calling thread: the coordinator)
├─ RunScheduler      which step may start now
├─ ResultCache       settled values from earlier runs
├─ RunPreviews       provisional values and derived previews
├─ RunnerReport      the report and observer snapshots
└─ RunWorkers        operation threads; post RunEvents {Preview, Progress, Done, Failed} back
```

Only the coordinator changes the report, the settled values and the cache, and only it calls the
observer. In **Sequential** mode it invokes each operation inline. In **Parallel** mode it starts
one `QThread` per running step; those threads only post events to a queue the coordinator drains
(waking at least every 25 ms).

The scheduler walks ready steps **in document order** and starts one when:

| Rule | Source |
|---|---|
| Sequential: nothing else is running | `ExecutionOptions::Sequential` |
| Its thread demand fits the remaining budget (1..64) | `ExecutionOptions::maxThreads`, the method's `threadLimit` |
| It is `reentrant`, or no non-reentrant step is running | `execution.reentrant` (default `false`) |
| None of its `exclusive` names is held by a running step | `execution.exclusive: ["gpu", …]` |

A failure marks the failed step and skips its transitive consumers; other branches continue. When
nothing can run any more, the remaining steps are cancelled and the phase is `complete`, `failed`
(with diagnostics) or `cancelled`.

### Previews and progress

`Invocation::publish(value)` posts a provisional value. The report shows it under the step's
`preview`, separate from settled `values`, and `RunPreviews` re-evaluates the `preview` function of
downstream methods that have one, so a slow step can show an approximate downstream result before
it settles. Preview values are never cached and never become inputs. `progress(fraction)` feeds the
Gantt percentage.

### Result cache

`ResultCache` keys each invocation by a SHA-256 of
`[step id, step type id, step type version, method id, method version, effective params, inputs,
full context, names and types of the declared outputs]`. A cached value is
revalidated against the current output checks before reuse; a value that no longer passes is dropped.
Failed, provisional and unfinished results never enter the cache; results that completed before a
cancellation stay.

The cache holds at most 256 entries and belongs to one coordinator at a time. A full cache drops
results that the current run has neither stored nor reused so far. A run with more results than that
keeps its first ones.

The workspace copies its caches into each job and adopts the job's caches when it finishes, even
when the run was superseded, so work done before an edit is not lost.

### The run report

Abridged, with illustrative timings:

```json
{
  "id": "…", "graph": { … }, "phase": "complete",
  "nodes":   { "source": {"status": "complete", "readyMs": 0.1, "startedMs": 0.1, "finishedMs": 0.2},
               "scale":  {"status": "complete", "readyMs": 0.2, "startedMs": 0.2, "finishedMs": 84.0} },
  "outputs": { "source": 7, "scale": 21 },
  "values":  { "source": {"number": 7}, "scale": {"number": 21} },
  "completed": 2, "total": 2, "elapsedMs": 84.3, "scopes": {}, "diagnostics": []
}
```

`outputs` holds each step's primary output; `values` holds every port. A component instance appears
both as its inner steps (`tool.first`, `tool.second`, with `scopes` mapping each back to
`{instance, node}`) and as a summary entry under its own ID. `InstanceSummary::status()` in
`runnerReport.cpp` states how the inner steps decide the status of that entry.

## B9. The Python bridge

```text
Flow (C++)                                   child process
pythonOperation(interpreter, worker, module, function)    src/flow/pythonOperation.cpp
└─ QProcess: <interpreter> -I -X utf8 -u worker.py <module.py> <function>
   ├─ stdin  ← {"inputs":…, "params":…, "context":…}   then close        python/smartflow/worker.py
   │                                                    ├─ load the registered module by path
   │                                                    ├─ stdout redirected to stderr for user code
   │                                                    ├─ call function(inputs, params, context)
   ├─ stdout → one JSON object per line:                └─ generator? stream its yields
   │     {"preview": v}  → Invocation::publish
   │     {"progress": f} → Invocation::progress
   │     {"value": v}    → the settled result (last line)
   ├─ poll every 15 ms: cancelled() → kill the process, return
   └─ non-zero exit → throw up to the last 4 KiB of stderr, from the start of a line, or "Python worker crashed/exited (exit code N)"
```

| Choice | Why |
|---|---|
| One fresh process per invocation | Isolation: crashes, global state and cancellation stay per step. Measured alternatives (a resident worker) were faster for tiny steps but change the lifetime contract (see the [roadmap](roadmap.md#python-worker-decision)) |
| `-I` isolated mode | The user's environment variables and site packages cannot change what runs |
| JSON lines on pipes | Encode and decode cost under 0.2 ms for a 45 KB image request; shared memory was not worth its complexity |
| Module path and function from the registry | A document cannot pick code. The SDK refuses functions that are not module-level |
| The worker loads the registered file itself | Same-size edits within a second still reload; package-relative imports work; a conflicting already-imported package is refused |

On the host side, `runtime::addPython()` (`src/runtime/runtime.cpp`) turns each `{method,
module, function}` from a runner request into a `Method` whose `run` is `pythonOperation(...)`.

## B10. Workspace state

`WorkspaceState` (`src/workspace/workspaceState.h`) is a `QObject` that owns, by value:

| Member | Role |
|---|---|
| `registry` (const) | Fixed for the editor session |
| `presets` | Named starting graphs for **Graph → Workflows** |
| `projectState` | The current project. `workspace()` derives the active graph and its view from it |
| `history` | `WorkspaceHistory`: undo and redo per graph |
| `recovery` | `WorkspaceRecovery`: the recovery file |
| `workflowLibrary` | `WorkspaceWorkflowLibrary`: named workflows file |
| `editing` | `WorkspaceEditing`: all edits, publication |
| `execution` | `WorkspaceExecution`: jobs, Live updates, displayed report |
| `log` | [WorkspaceLog](../src/workspace/workspaceLog.cpp) keeps the active document's recent events in memory |
| `files` | `WorkspaceFiles`: opens, imports, exports and saves the files a person chooses |
| `componentCommands` | `WorkspaceComponentCommands`: create, insert, expand, update |

It has no widget pointer. It talks to the UI only through signals. It also owns the order of a
session's start: `restore()` before the views are built, `viewsReady()` after, and no write to the
recovery file in between.

Commands read and write the saved view through `workspaceView.h`, and build the next graph with the
plain functions in `graphEdits.h`, which take a graph and return a new one.

### History

Undo entries store the changed **fields** of the workspace, not snapshots of everything.
`WorkspaceHistory` keeps one stack pair for the active graph and one per inactive graph, so
switching graphs keeps each graph's undo. A `WorkspaceLoad` entry (opening a graph or workspace)
restores a shared panel-layout field only if it still has the value the load wrote, so undoing a load
does not overwrite a layout change made since.

### Run coordination

| Mechanism | What it prevents |
|---|---|
| `generation` token, captured by every job callback | A late progress or finish from a superseded run reaching the screen |
| `invalidate()` on every graph or context change | Showing a report that belongs to another graph |
| `lastRunInvalidated()` emitted before replacement progress | A host keeping a stale result |
| Pending requests (manual, Live debouncing, Live ready) | Starting a second job while one is stopping; losing a Run pressed during a cancellation |
| `QPointer` checks after each emit | Continuing after a host slot destroyed the editor |
| `HostSafe` controls ([hostSafe.h](../src/workspace/ui/hostSafe.h)) | Qt using a selector, field or Gantt row that a host deleted in answer to its choice |
| `~WorkspaceExecution` waits for the job | A worker thread outliving the editor |

### Log history

The [table model](../src/workspace/workspaceLog.h) observes the workspace's internal run and issue
signals on the UI thread. A run starts before the worker assigns its ID. The first accepted
snapshot associates that ID with the start entry. The model tracks step status so repeated
progress updates do not repeat rows. For components it records the inner steps and maps each
one to its instance through `scopes`. The report remains the source of execution state.

Each workspace keeps at most 2,000 rows. A sequence number orders events even when timestamps
coincide. The model stores UTC timestamps and shows local time at receipt on the UI thread. Use the
Gantt for execution durations. In the table, summaries are limited to 256 UTF-16 code units and
diagnostic details to 8,192. Long texts keep their start and end. History excludes the graph, input
context, previews and results. Diagnostic text can still contain paths or exception values. Projects
and recovery files contain no Log data.

The table and the panel are the generic ones of the [log module](../src/applog/README.md).
`WorkspaceLog` turns workspace signals into events, and `WorkspaceLogWidget` adds the run list, the
selected node filter and the way back to a node.

`WorkspaceLog` also sends each entry to the Qt logging category `smartflow.workspace`, with the IDs
known at that moment and the whole diagnostic. The text is not shortened here, because the log file
hides secrets first and a cut could separate a secret from its name. The messages go out after the
table is up to date, because a message handler can change or delete the workspace. A library never
installs a Qt message handler, so the host decides where that text goes. By default the category
lets warnings and errors through. The desktop app turns on its info messages too. Opening another
graph clears the table, and one more message says that the active run ended. Closing the app during
a run writes no such message, only the end of the session.

### Log files and crash reports

[DesktopLogging](../src/app/desktop/desktopLogging.cpp) starts an `applog::Session` after the desktop app parses its options. The session receives Qt messages from the process. Embedded widgets use the host's Qt message handler.

```mermaid
flowchart TB
    Workspace["WorkspaceLog"] --> Model["LogModel"]
    Model --> Panel["LogPanelWidget"]
    Panel --> Widget["WorkspaceLogWidget"]
    Workspace --> Qt["smartflow.workspace"]
    Qt --> Host["Embedded host handler"]
    Qt --> Session["Desktop session"]
    Session --> Writer["Writer thread<br/>JSON Lines files"]
    Session --> Tail["Mapped tail file"]
    Tail -. optional copy .-> Crash["Crashpad<br/>Local crash reports"]
```

```text
any thread                                             writer thread
qCWarning() / applog::write()
  └─ hide secrets, shorten
     ├─ copy to the tail (mapped memory, 256 KiB)
     ├─ copy to a bounded queue ───────────────────►   write to <app>-<UTC time>-<process>-<part>.jsonl
     └─ observer, previous Qt handler                  rotate at 10 MiB
```

- **Retention.** Keep five parts per session. At startup, clean up inactive sessions older than 30 days or beyond 200 MiB in total. The optional handler keeps up to ten crash reports.
- **The logging thread never waits for the disk,** except up to 2 seconds for a fatal message, after
  which the app ends anyway. When the queue is full, debug and info are dropped before warnings, and
  the file says how many are missing.
- **The last lines survive a crash.** The system writes the mapped tail to disk even when the process
  is stopped. A normal exit removes the tail, so one that stays behind usually belongs to a session that
  ended suddenly.
- **A failing disk does not stop the app.** The writer tries again after a minute.
- **Optional crash reports.** `crashpad_handler` writes the dump and copies the
  tail next to it. It covers memory errors, stack overflow, uncaught exceptions, `abort()`,
  `qFatal()`, failed `Q_ASSERT` checks, heap corruption and invalid C runtime parameters. Windows ends
  a process at once for a fast-fail, such as a detected stack overrun, and that leaves no dump.
- **A crash of a Python step is not a crash of the app.** It ends the step's own process, and the step
  reports it.

### Recovery

`WorkspaceRecovery::store()` runs after every accepted publication (synchronously; measured at
about 3 ms for a standalone write, and kept synchronous on purpose, see the
[roadmap](roadmap.md#recovery-decision-after-the-workspace-changes)):

1. Take `workspace.json.lock` (`QLockFile`, 100 ms), else report *"Workspace is busy."*
2. Read the file on disk and compare it with what this window last saw (`autosaveRevision`, or a
   SHA-256 of the bytes for a file without one). A different file means **another window saved**: refuse
   and ask the user to save a copy.
3. Use `projectForFile` to write the project with a new `autosaveRevision` UUID through
   `QSaveFile` (written in full, then
   renamed over the old file).

`restore()` runs once at startup, before writes are enabled. An unreadable file is reported and
copied to `workspace.json.unreadable`; the old copy is replaced only once the new one is written.

## B11. The UI layer

`WorkflowWorkspaceWidget` is a thin public facade: its methods forward to `WorkspaceState`
members, and its signals are re-emitted from the state's. `WorkspaceUi` assembles the editor from
one collaborator per area and tells each of them what changed. A collaborator builds its own
controls and is the only one that changes them:

| Collaborator | File | Area |
|---|---|---|
| `WorkspaceToolbar` | `workspaceToolbar.cpp` | File and Graph menus, mode selector, run button and status |
| `WorkspaceFileDialogs` | `workspaceFileDialogs.cpp` | The path of every file a menu opens, imports, exports or saves |
| `WorkspaceDock` | `workspaceDock.cpp` | The dock panels, their selectors and dividers |
| `WorkspaceLogWidget` | [workspaceLogWidget.cpp](../src/workspace/ui/workspaceLogWidget.cpp) | A filtered table, details and explicit copy or export below the dock |
| `WorkspaceRunSettings` | `workspaceRunSettings.cpp` | The scheduling popup |
| `WorkspaceGraphPanel` | `workspaceGraphPanel.cpp` | Step chooser, undo and redo, the canvas and its zoom tools |
| `CanvasWidget` | `canvasWidget.cpp` | Painting, drag gestures, keyboard focus |
| `CanvasScene` | `canvasScene.cpp` | Where the cards, ports and wires are and what is under a point. Reads the step types again only when the graph changed |
| `WorkspaceInspectorPanel` | `workspaceInspectorPanel.cpp` | The selected step: method, parameters, inputs, run result |
| `ParameterForm` | `parameterForm.cpp` | One field per parameter, used by the inspector and Use mode |
| `WorkspaceViewerPanel` | `workspaceViewerPanel.cpp` | The host's Viewer or the default Viewer |
| `WorkspaceGanttPanel` | `workspaceGanttPanel.cpp` | The execution Gantt |
| `WorkspaceComponentsMenu` | `workspaceComponentsMenu.cpp` | Components menu |
| `ComponentDialog` | `componentDialog.cpp` | The Create component dialog |
| `WorkspaceUsePanel` | `workspaceUsePanel.cpp` | Use mode panel |
| `WorkspaceBannerWidget` | `workspaceBannerWidget.cpp` | Validation issues and recovery warnings below the header |

| State signal | UI entry point | When |
|---|---|---|
| `workspaceUpdated(changes)` | `WorkspaceUi::refresh(changes)` | After each publication |
| `workspaceAboutToBeReplaced()` | `discardDrafts()` | Before a document replacement, so a half-typed value cannot commit into the new document |
| `runStateChanged()` | `refreshRunState()` | Run starts, stops, cancels |
| `runProgressChanged()` | `refreshProgress()` | Each progress snapshot, and when a run starts or stops waiting for the previous one |
| `schedulingChanged()` | `syncScheduling()` | Run settings changed |
| `issuesChanged(list)`, `recoveryIssueChanged(msg)` | `WorkspaceBannerWidget` connects `showIssues()` and `showRecoveryIssue()` itself | Validation issues, refusals and recovery warnings. The banner shows the first three issues and counts the rest |

These connections are `Qt::DirectConnection`: the UI is up to date **before** the state continues
and before the host's own slots run. Widgets never edit the document directly; they call
`WorkspaceEditing` or `WorkspaceComponentCommands`, or pass a whole new workspace to
`editing.applyView()` (the dock does this for layout changes).

## B12. Components inside the engine

| Function (`src/flow/component.h`) | Used for |
|---|---|
| `componentCandidates(graph, registry, nodes)` | The rows the **Create component** dialog offers: ports and parameters that could be exposed, and which ones must be |
| `makeComponent(...)`, `Component::fromGraph(...)` | Builds a definition from the chosen nodes and rows |
| `collapsed(graph, nodes, component, instanceId)` | Replaces the nodes by one instance; refuses a cycle through it |
| `expanded(graph, instanceId, &ids)` | Replaces an instance by its steps, keeping mapped wires |
| `flattened(graph)` | The graph as it runs: instances replaced by their steps, with `scopes` |

Flattened step IDs are `instance.node` (`tool.first`), or `c.<hash>` when that would exceed 80
characters. They are stable, so cache entries and Gantt rows survive edits elsewhere. Exposed
control values are applied to the inner steps before they are validated. Flattening itself is in
`graphFlattening.cpp`, which validation and the execution plan also use.

### Component definitions on disk

The [project reader](../src/flow/persistence/project.cpp) accepts definitions embedded in nodes
and resolves references against the saved library. The [library](../src/flow/persistence/componentLibrary.cpp)
collects definitions from graphs, resolves ID conflicts and checks whether removal would leave a
graph without a definition. The [graph storage helpers](../src/flow/componentStorage.cpp) support
the same file and memory forms for standalone graphs.

```mermaid
flowchart LR
    Project["Project v1 or v2"] --> Read["readProject"]
    Portable["Portable schema 2 graph"] --> Resolve["graphFromFile"]
    Read --> Memory["Graph in memory<br/>Definition attached to each instance"]
    Resolve --> Memory
    Memory --> Engine["Validation and execution"]
    Memory --> SaveProject["projectForFile<br/>Project v2 shared library"]
    Memory --> SaveGraph["graphForFile<br/>Portable graph library"]
```

## B13. Compatibility rules

These are promises, enforced by `tests/core/` against the reference fixtures in
`tests/fixtures/`:

- Graphs require schema 2, including in workspaces and component definitions at version 1.
  Projects save at version 2 and can read version 1 projects containing schema 2 graphs.
  Unknown keys are retained. A5 has the exception.
- Unknown step types and methods are retained on load and save; execution reports them as
  unavailable.
- A component instance keeps its step IDs. A graph can run from a portable export or from its
  in-memory definitions.
- Node IDs, wiring and positions survive undo and redo. A refused edit leaves the document intact.
- Recovery writes are atomic and protected against stale writers.

## B14. Tests

`tests/CMakeLists.txt` defines eight tests and adds `applog-crash` when crash reports are enabled.

| CTest name | Executable or script | What it covers |
|---|---|---|
| `core` | `tests/core/` (links `Flow` only) | Registry, validation, components, persistence, plan reuse, scheduling, previews, cache identity, report shape, fixture compatibility |
| `applog` | [tests/applog.cpp](../tests/applog.cpp) (Qt Core) | Log files, levels, redaction, full queue, rotation, cleanup, several processes, unavailable folder, sudden end, `qFatal()` |
| `applog-panel` | [tests/applogPanel.cpp](../tests/applogPanel.cpp) (offscreen) | The generic Log table and panel, without SmartFlow |
| `applog-crash` | [tests/applogCrash.cpp](../tests/applogCrash.cpp) (Windows, with crash reports on) | Ten kinds of crash on two threads (nine in a Debug build): one dump each that names the function, the last log line, kept reports, nothing sent |
| `workspace-state` | [tests/workspaceState.cpp](../tests/workspaceState.cpp) (Qt Core) | Startup order, restore issues, validation reports, graph edits, placement of new steps, step IDs, Log retention and isolation |
| `workspace` | `tests/workspace/` (Qt Test, offscreen) | Edits, undo/redo, recovery, run lifecycle, Live updates, Use mode, canvas, inspector, host reentrancy and [Log interactions](../tests/workspace/log.cpp) |
| `python-host` | `tests/test_python_host.py` | Bundled interpreter, worker event order and isolation, crashes, runner request envelope, projects, components, image demo, parallel overlap |
| `cpp-headers` | `tools/check_cpp_headers.py` | File names, matching headers, first includes, include-only public stubs |
| `boundaries` | `tools/check_boundaries.py` | Layer include rules, headless Qt modules, exported targets (B1) |

While you work on one area, run only its tests: `workspace-test canvas` runs an area,
`workspace-test contextInsertDragDeleteUndo` one test, and `workspace-test -functions` lists them all.

Offscreen tests do not prove native desktop usability. `tests/desktop.py` and the external Qt host
check the installed application; see the [verification guide](verification.md#reproduce-the-checks).

| Change | Minimum check |
|---|---|
| Step types, validation, runner | Release build; `ctest -C Release -R '^core$'` |
| Editor, workspace, interactions | Release build; `ctest -C Release -R '^workspace'`; try the journey in the native app |
| Python SDK or bridge | Release build; `ctest -C Release -R '^python-host$'` |
| Log module | Release build; `ctest -C Release -R '^applog'`; for the panel also `^workspace` |
| Public API, packaging, host integration | Full CTest, install, installed Python checks, external Qt host |

## B15. Adding a step: recipe

Example: a C++ `number.offset` step with one native method.

**1. Write the operation** as a function of its `Invocation`. Read inputs and parameters; for a
long loop, check `call.cancelled()` and report `call.progress(f)`; throw `std::runtime_error` to
fail the step with a message.

```cpp
const Operation add{[](const Invocation& call) {
  return call.inputs.value("number").toDouble() + call.params.value("amount").toDouble();
}};
```

**2. Declare the method** in the code that builds your registry (for the sandbox,
`src/app/demo/demo.cpp`):

```cpp
Method native{"add-native", "Add · C++", {{"amount", "Amount", Number{1}}}, add};
native.execution.reentrant = true;                       // no shared state: may run in parallel
```

**3. Declare the step and register it:**

```cpp
Step offset;
offset.id = "number.offset";
offset.title = "Offset number";
offset.inputs = {{"number", "number@1"}};
offset.outputs = {{"number", "number@1"}};
offset.methods = {native};
registry.add(offset);
```

It now appears in **Add node**, and the inspector builds a number field for `amount`.

**4. For a Python method instead**, write a module-level function and use
`pythonOperation(runtime::python(), runtime::worker(), modulePath, "offset")` as the operation, or,
from Python, `Registry.register(step, [(method, offset)])`.

**5. Version deliberately.** Change the method version when the same inputs could give a
different result (the cache keys on it). Change the step type version when ports change
incompatibly. Never change the meaning of an existing `id@version`.

**6. Test it** in `tests/core/` (headless, through `execute()` or an `ExecutionPlan`), and in
`tests/test_python_host.py` for a Python method.

Checklist:

- [ ] Step type and method IDs and versions are new or unchanged in meaning
- [ ] Parameters have defaults and, for numbers, `min`/`max`
- [ ] The operation is a pure function of inputs, params and context, or declares what it shares
      (`reentrant: false`, `exclusive`)
- [ ] Long operations poll `cancelled()`
- [ ] Output type matches what the operation returns (checked at settle time)
- [ ] `core` (and `python-host`) green

---

# Part C: Can we reuse it in another app?

## C1. Verdict

**Yes, and it is designed for it, if the other app uses Qt 6.**

- `Flow` depends only on Qt Core and the standard library. It knows nothing about widgets, the
  desktop app, the demo steps or Python packaging.
- The editor is one widget, `WorkflowWorkspaceWidget`, configured with a registry and initial data.
  It does not create windows or menus outside itself and needs no global state.
- The SDK installs as a CMake package (`SmartFlow::Flow`, `SmartFlow::WorkflowWorkspaceWidget`)
  with its own headers. It was verified from a relocated install with an external Qt host and seven
  CMake discovery cases.
- For an application that is not Qt, the engine can still be used **out of process** through
  `smartflow-run` and JSON, as the Python SDK does.

## C2. Three integration routes

| Route | Link | You provide | You get |
|---|---|---|---|
| **Embed the editor** | `SmartFlow::WorkflowWorkspaceWidget` | `WorkflowWorkspaceWidgetOptions`: registry, initial workflow data, optional context, presets, autosave path, optional Viewer, run options | The full editor in your window; signals `progress`, `finished`, `lastRunInvalidated`, `workspaceChanged`, `projectChanged`, `diagnostic`… |
| **Headless C++** | `SmartFlow::Flow` (Qt Core only) | A registry and a graph | `validate()`, `execute()`, `ExecutionPlan` for repeated runs, project and component helpers |
| **Out of process** | `smartflow-run` | A JSON request on stdin | A JSON report on stdout. The Python SDK wraps this |

The [Qt host example](../examples/qt-host/main.cpp) embeds the editor in about 50 lines. The essential part:

```cpp
WorkflowWorkspaceWidgetOptions opts;
const Method hello{"hello", "From host", {}, [](const Invocation& c) { return c.context.value("greeting"); }};
opts.registry.add({"host.greeting", "Greeting", {}, {{"text", "text@1"}}, {hello}});
opts.context = {{"greeting", "Hello from the external application"}};
opts.initialWorkflowData = WorkspaceData{graph}.workspace();
opts.viewer = label;                                       // the host's own Viewer widget
auto editor{new WorkflowWorkspaceWidget(std::move(opts), &host)};
QObject::connect(editor, &WorkflowWorkspaceWidget::finished, label, [&](Object run) {
  label->setText(run["outputs"].toObject()["greet"].toString());
});
```

A headless host reuses a compiled plan:

```cpp
smartflow::ExecutionPlanCache plans;
const smartflow::ExecutionPlan plan{plans.prepare(graph, registry)};
if (plan.diagnostics().isEmpty()) {
  std::atomic_bool stop{false};
  smartflow::Cache cache;
  const smartflow::Object first{plan.run({}, stop, {}, &cache)};
  const smartflow::Object second{plan.run({{"revision", 2}}, stop, {}, &cache,
                                          {smartflow::ExecutionOptions::Parallel, 4})};
}
```

## C3. What transfers, piece by piece

| Piece | Reusable in another Qt app? | Notes |
|---|---|---|
| `Flow`: registry, validation, plan, scheduler, cache, report | **As is** | Qt Core only. Operations are `std::function`s |
| Persistence: `WorkspaceData`, `Project`, `Component` | **As is** | Versioned JSON, portable graph exports. Unknown keys are retained (exception in A5) |
| `pythonOperation` and `worker.py` | **As is** | Needs a Python interpreter and the worker script path. The bundled runtime is optional |
| `WorkflowWorkspaceWidget` | **As is** | Supply your own Viewer and use the built-in Log |
| Recovery file and workflow library | **Optional** | Off when `autosaveFile` is empty |
| `smartflow-run` | **Almost** | Its registry includes the demo's number and image steps; a product runner would register its own |
| `src/app/demo/*`, the image Viewer | **No** | Sandbox samples. The *pattern* (a registry factory, a Viewer attached to signals) is the reusable part |
| Packaging | **Platform-specific** | Windows stages private Qt and Python runtimes. Linux uses system dependencies |

## C4. Contracts a host must keep

| Contract | Detail |
|---|---|
| **Widget ownership** | The editor takes Qt parent ownership of the Viewer you pass. Omit `autosaveFile` for a memory-only session. Create and destroy the editor on the UI thread |
| **Signals on the UI thread** | Every widget signal is emitted on the UI thread. A slot may call back into the editor, or delete it: the editor checks for that. Prefer `deleteLater()`: Qt still uses the control that gets the focus from a text field |
| **Callable lifetime** | A plan keeps the registry's callables alive, but objects they capture by reference belong to the host and must outlive every invocation, including background jobs |
| **Thread safety of operations** | An operation may run on a worker thread. Declare `reentrant: true` only if concurrent calls are safe; use `exclusive` names for shared resources. Limits apply within one run, not across runs |
| **Cancellation** | Cooperative: long native operations must poll `Invocation::cancelled()` |
| **Context** | Snapshotted at the start of each run. Anything that changes results (a data revision, a time, a seed) belongs in the context, or the cache will reuse old results |
| **Versioning** | Bump the method version when a method's results change; the cache cannot see code changes |
| **Logging** | The widget reports through the Qt logging category `smartflow.workspace`. Warnings and errors are on by default. Choose the destination with your own Qt message handler and the level with category rules |
| **Observer** | Called on the thread that started the run. If it throws, the run is cancelled and the exception reaches the host after the workers stop |
| **One cache per coordinator** | Give concurrent runs their own `Cache` and stop flag |
| **Trust** | Only the host's registry maps documents to code. Do not build registrations from document content |

## C5. The design principles, for any app

These made SmartFlow easy to embed and safe to extend; they apply to other stacks.

1. **Documents describe, registries implement.** A saved graph names versioned step types and
   methods; only the host maps them to code. Imported files can never run arbitrary code.
2. **One engine, many entry points.** The desktop app, an embedded widget, a C++ program and a
   Python script call the same plan and scheduler, so behaviour cannot drift between them.
3. **The engine is a function.** `run(graph, registry, context, stop, observer, cache, options) →
   report`. Which run is current, what is displayed, and when to rerun are the caller's business.
4. **Compile once, run many.** An immutable plan shared by value; a registry snapshot taken at
   compile time; recompilation only when the graph or the registrations really change.
5. **Prepare, then publish.** Every edit computes the complete next document first; a refusal
   changes nothing. One value, swapped atomically, instead of many fields kept in sync.
6. **Background work, foreground truth.** Runs execute off the UI thread; their results come back
   tagged with a generation token, and only the current generation reaches the screen.
7. **Cache by full identity.** Step, versions, effective parameters, inputs, outputs and context.
   Settled results are rechecked before reuse; provisional ones never enter.
8. **Process isolation for foreign code.** Python steps run in fresh, isolated children with a
   JSON protocol; a crash, a hang or a cancellation affects one step.
9. **Keep unknown data.** Unknown keys and unregistered steps survive load and save, so newer files
   pass through older tools. The one gap is the top level of a workspace file.
10. **Enforce the architecture in CI.** Layer rules, headless Qt modules and SDK exports are
    checked by a script in the test suite, not only described in a document.

## C6. Limits to know before reusing it

| Limit | Consequence | Where to change it |
|---|---|---|
| 64 nodes, 256 edges per graph; 1,024 flattened steps | Sized for interactive editing; large batch graphs are refused | `GraphView::shapeIssue`, `validation.cpp` |
| Components one level deep | No nested components | `componentDefinition.cpp` |
| A fresh Python process per invocation (~80 ms) | Many tiny Python steps are dominated by start-up | `pythonOperation.cpp`; a resident worker was measured and rejected for now ([roadmap](roadmap.md#python-worker-decision)) |
| JSON values everywhere | Large binary data (images) is base64 PNG; images limited to 1024 px per side in the demo | `imageDemo.cpp`; a handle-based transport would be needed for big data |
| Result cache in memory, 256 entries | No reuse across sessions | `resultCache.cpp` |
| Synchronous recovery writes | Each edit waits for a small local write (~3 ms measured) | `workspaceRecovery.cpp`; the roadmap lists what a background writer would need |
| One run at a time per editor | A new run cancels or queues behind the current one | `workspaceExecution.cpp` |
| Installed dependencies | Windows stages private Qt and Python runtimes. Linux requires Qt and Python on the target machine | `CMakeLists.txt`, `cmake/PythonRuntime.cmake`, `cmake/package_python.py` |
| JSON file limit 16 MiB | Very large projects are refused | `jsonFile.cpp` |

---

## Appendix: glossary

| Term | Meaning |
|---|---|
| Node | One box in a graph: an ID, a step type reference, a method reference, parameters |
| Step | The work of one node in a run. Expanding a component gives the steps `instance.node` |
| Step type | A registered, versioned kind of work: its input and output ports, each with a type |
| Method | One versioned way to run a step type: parameters, execution policy, code |
| Registry | The host's table of step types and methods, with their callables |
| Operation | The callable that runs a method: `QJsonValue(const Invocation&)` |
| Invocation | What an operation receives: inputs, params, context, cancellation, publish, progress |
| Settled value | A step's final, checked output; the only kind used as input and cached |
| Preview | A provisional value published during a run; displayed, never used as input |
| Execution plan | A compiled, immutable `(graph, registry)` ready to run many times |
| Context | Host-supplied JSON every operation receives; part of the cache key |
| Workspace | A graph plus its view (positions, selection, viewport, panels) |
| Project | Several graphs, a component library, and a view per graph |
| Component | A small graph packaged behind exposed inputs, outputs and controls |
| Instance | A node that names a component ID and version and holds its definition in memory |
| Use mode | The editor showing one instance as a simple tool |
| Live updates | Automatic rerun after each change |
| Recovery file | The editor's autosave, `workspace.json`, with stale-writer protection |
| Host | The application that supplies the registry and embeds or calls SmartFlow |

## Host supplement · Selection and file origin

The host interfaces from `3cd9788` are integrated against main at `ea004c3`.
Both run on the UI thread.

```mermaid
flowchart LR
    Pick[Host pick] --> Check[Validate node ID]
    Check --> Draft[Check focused draft] --> View[Workspace selection] --> Inspector
    Open[File menu Open] --> Accept[Accept document]
    Accept --> Signal[documentOpened path and sequence] --> Host[Host asset root]
```

[WorkflowWorkspaceWidget](../src/workspace/ui/workflowWorkspaceWidget.h)
accepts `selectNode(id)` for a single active graph node. This view change
preserves the current report, undo and redo. An invalid or ambiguous ID fails
without changing selection. Selecting the current node succeeds silently.
If the inspector has a focused, modified text field, finish the edit before
switching nodes. A refused switch leaves the draft in place.

[WorkspaceFiles](../src/workspace/workspaceFiles.cpp) supplies the chosen path
when File Open succeeds, including reopening identical contents.
`documentOpened(path, sequence)` does not fire for programmatic loads, recovery, imports,
refused documents or cancellation. The host tracks its own programmatic paths.
Keep paths out of portable project JSON. Public notifications can be reentrant. Track the highest open sequence per widget and ignore older deliveries.

## Host supplement · Portable scheduling

On `feat/portable-scheduling` from `612243f`, the native scheduler and the portable coordinator
share [RunSlot and RunDispatch](../src/flow/execution/portableRun.h). Both track waiting,
running and finished work, choose a ready step and release capacity. The native
[RunScheduler](../src/flow/execution/runScheduler.cpp) retains Qt resource policies and the full
execution plan. Its workers, cache, Python integration and desktop reporting stay native.

```text
Qt execution plan → RunScheduler → shared dispatch → native workers
External registry → PortableRun  → shared dispatch → host operations
                         ↑                            │
                         └─ progress, preview, result ┘
```

[PortableRun](../src/flow/execution/portableRun.cpp) compiles typed dependencies, checks required
inputs and cycles, and accepts progress, partial results, settlement and cancellation. Build the
same source into Flow or a freestanding WebAssembly module. Create a fresh coordinator for each
run and keep payloads in the host. A streaming consumer can start on a partial while its producer
runs. Only settled results can satisfy ordinary inputs. A failure blocks required consumers while
independent branches may finish. The host stops its own workers on cancellation.
See [ABI version 1](integration.md#external-event-loop-and-webassembly) for limits and return codes.

## Shared SDK and worker transport

On `feat/shared-smartflow-sdk` from `dcf1b2f`, the [TypeScript SDK](../sdk/typescript/README.md) packages the coordinator with a typed runner. Its [bridge](../sdk/typescript/src/sandbox.ts) reads the module limits and asks the coordinator about proposed wires, missing inputs and cycle groups. A reusable draft coordinator handles hover checks. Each run gets a fresh instance. Hosts supply their operations and data.

```text
Workspace defaults JSON ─┬─ CMake → Qt layout and history
                         └─ SDK build → TypeScript layout and history
Browser editor → graph edits → proposed connection checks
TypeScript registry → operation lookup ┬─ SDK runner → WebAssembly scheduling
                                      └─ single operation → host callback
Qt registration → numeric constraints → draft, inspector and execution checks
Trusted child → runProcess → runProcessResult → host outcome
```

The [workspace defaults](../src/flow/persistence/workspace-defaults.json) define grid positions, viewport limits and panel bounds. Both readers normalize the same [fixture](../tests/fixtures/workspace-normalization.json). The standalone schema 2 adapter maps step references to the runner's version 1 model. Native projects and components keep their existing formats.

[Number](../src/flow/stepRegistry.h) can require integers. The inspector restores an invalid draft and exposes the error to accessibility tools. Execution checks saved values and defaults before dispatch. [ProcessWorker](../src/flow/processOperation.h) manages a trusted child process, cancellation and JSON transport. Each adapter owns its message protocol. A Windows host may request a kill-on-close job for a worker that waits for its input before spawning children.

On `feat/workflow-editing-sdk` from `9efb7b4`, [graph edits](../sdk/typescript/src/graph-edits.ts) detach displaced wires before validating replacements. [Canvas geometry](../sdk/typescript/src/canvas.ts) accounts for the taller card when placing a neighbor. The [browser history](../sdk/typescript/src/history.ts) stores graph and position snapshots. Qt tracks graph scopes and workspace loads separately. Both consume the same geometry constants and history depth.

The [operation resolver](../sdk/typescript/src/operation.ts) binds contract and algorithm versions and normalizes settings for both the compiler and external schedulers. A host supplying settled inputs retains its own payload checks and resources. The registry checks draft fields without requiring complete wiring. For child processes with a single terminal object, `runProcessResult` checks message order, cancellation and exit status before the host decodes the final value.
