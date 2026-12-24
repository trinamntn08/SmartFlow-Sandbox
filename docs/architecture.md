# SmartFlow Sandbox system architecture

SmartFlow Sandbox is a native Qt workspace for authoring and running directed workflows. The workspace holds the project being edited. The shared C++ Flow library validates and runs a snapshot of a graph. A standalone window, an embedded Qt host, a headless C++ host, and a Python host reach the same engine through different entry points.

The guide describes the issue #3 integration at `047d43a` on `codex/issue-3-refactor-integration`, based on `7211267`. This Markdown file is the source for the [matching PDF](SmartFlow-Sandbox-System-Architecture.pdf).

**Start here** · [System boundaries](#system-boundaries) · [Follow one run](#follow-one-run) · [Source reading order](#source-reading-order)

**Technical design** · [Documents and identities](#documents-and-identities) · [Workspace widget](#workspace-widget) · [Edits and recovery](#edits-and-recovery) · [Validation and compilation](#validation-and-compilation) · [Scheduling and reports](#scheduling-and-reports) · [Python boundary](#python-boundary) · [Components](#components) · [Build and verification](#build-and-verification)

## System boundaries

```mermaid
flowchart LR
    Qt["Desktop app or embedded Qt host"] --> Widget["WorkflowWorkspaceWidget"]
    Widget <-.-> Files[("Local JSON files")]
    Widget --> Flow["Flow engine"]
    Cpp["Headless C++ host"] --> Flow
    Py["Python host"] --> SDK["Python SDK"] --> Runner["smartflow-run"] --> Flow
    Flow --> Native["C++ operation<br/>In-process"]
    Flow --> Worker["Python operation<br/>Separate worker process"]
```

| Layer | Responsibility |
| --- | --- |
| Desktop app | Creates the window, finds local paths, registers demo operations, opens a startup document, and supplies its image Viewer. |
| Workspace widget | Owns an editing session. Coordinates the retained project, canvas and panels, history, file commands, and background runs. |
| Flow | Defines graph and project operations, validates the graph against a registry, compiles dependencies, and executes operations. It can run with Qt Core alone. |
| Runtime and CLI | Locate the Python runtime and worker, bind trusted registrations, and translate a JSON request into a Flow run. |
| Python SDK and worker | The SDK starts the CLI for an entire graph. A separate worker runs one Python operation when Flow dispatches it. |

The graph supplies **which operations to run, how they are wired, and their settings**. The host supplies **implementations and external input context**. The project adds editing state, and the run report carries transient execution state. The desktop path uses local files and processes.

[Desktop startup](../src/app/desktop/desktopApplication.cpp) · [Workspace widget API](../include/smartflow/workflowWorkspaceWidget.h) · [Flow API](../include/smartflow/flow.h) · [CLI](../src/app/runner/main.cpp) · [Python SDK](../python/smartflow/__init__.py)

## Follow one run

Open the **Number scale** example in the native window and select **Scale number**. The graph contains `source` and `scale`. One edge maps `source.number` to `scale.number` and the scale node sets `factor` to `3`. [Number scale graph](../examples/number.graph.json)

```powershell
$profileDir = Join-Path ([System.IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString())
$env:SMARTFLOW_TEST_DATA_DIR = $profileDir
& .\out\bin\smartflow-sandbox.exe .\examples\number.graph.json
Remove-Item Env:SMARTFLOW_TEST_DATA_DIR
```

1. **Run pipeline** invokes `WorkflowWorkspaceWidget::start()`. The workspace captures the active graph, registry, context and execution options. `WorkspaceExecution::begin()` starts a Qt background job.
2. The job prepares an `ExecutionPlan`. The `source` node has no upstream dependency. The `scale` node waits for `source` even though both operations are already registered.
3. The native `constant` operation produces `7`. Once it settles, the scheduler releases `scale`. The bridge calls `scale(inputs, params, context)` in a fresh Python process with `inputs.number = 7` and `params.factor = 3`.
4. The Python process returns `21`. Flow verifies and settles the output. The workspace receives the report on the UI thread, and the selected output appears in Viewer. Read `values["scale"]["number"]` for the named output or `outputs["scale"]` for the primary output.
5. Change **Factor** to `4` and run again. The edit invalidates the displayed report. Flow can reuse the unchanged source output and computes `28` for the scale step. Undo restores the previous factor.

The Inspector also lets you switch `scale` to `multiply-native`. Both algorithms are registered under `number.scale`, so the same port schema and wire apply.

```text
Click Run -> snapshot graph -> prepare plan -> source settles 7
         -> scale receives 7 -> Python returns 21 -> report -> Viewer
```

[Run coordinator](../src/workspace/workspaceExecution.cpp) · [Plan compiler](../src/flow/execution/executionPlan.cpp) · [Number registrations](../src/app/demo/demo.cpp) · [Scale operation](../examples/scale.py) · [Viewer value lookup](../src/workspace/ui/workspaceViewer.cpp)

## Documents and identities

| Document | Stored representation |
| --- | --- |
| Graph | `schemaVersion: 2`, `id`, `nodes`, and directed `edges`. Every node has its own ID, versioned `stepType` and `algorithm` references, and saved `params`. |
| Workspace | `workspaceVersion: 1`, one graph, node positions, selection, viewport, and panel layout. |
| Project | `projectVersion: 1`, a project ID, one or more graphs, a component library, `workspace.active`, per-graph views, and shared panel layout. |
| Component | `componentVersion: 1`, a versioned identity, title, body graph, and mappings for exposed inputs, outputs, and controls. |

Each wire stores two endpoint objects in JSON. For example, `source.number` is represented as `{"node":"source","port":"number"}`. Equality uses node ID and port name. Additional endpoint annotations can survive a round trip. A node ID identifies the instance graph-wide. A registry reference identifies a declaration by ID and exact version. Algorithm selection is scoped to the node's step type.

```json
{
  "id": "scale",
  "stepType": {"id": "number.scale", "version": 1},
  "algorithm": {"id": "multiply-python", "version": 1},
  "params": {"factor": 3}
}
```

Flow uses Qt JSON values for interchange. Private `GraphView` and typed endpoints and references index the original objects and preserve document order. `readProject()` wraps either a graph or a workspace as a project. `workspaceOf()` composes a graph and its view for editing or export. `withWorkspace()` applies the resulting graph and view back to a project. The installed model classes `Project`, `WorkspaceData`, and `Component` wrap the same operations.

Document loading rejects unsupported graph schema versions in standalone graphs, workspace graphs and a project's graph list. Component validation also rejects an unsupported body graph at insertion or execution. A loaded document can retain an unregistered step or an invalid embedded definition for inspection and export, with diagnostics when execution is attempted. Unknown JSON keys can survive load and save, including opaque fields within a retained node position or viewport. Known view coordinates are normalized and bounded.

[Graph view](../src/flow/graphView.cpp) · [Reference types](../src/flow/graphTypes.h) · [Project format](../src/flow/persistence/project.h) · [Workspace example](../examples/number.workspace.json) · [Project example](../examples/number.project.json)

## Workspace widget

The embeddable `WorkflowWorkspaceWidget` is the public Qt entry point. Its private implementation owns `WorkspaceState` and `WorkspaceUi`. The widget gives state the nonvisual startup options through `WorkspaceStartup`. Within state, `ProjectState` retains one current project. `activeGraph()` and `workspace()` derive snapshots from it. Changing those returned JSON values does not edit the widget.

| Part | Owns or coordinates |
| --- | --- |
| `WorkspaceEditing` and `WorkspaceHistory` | Candidate project edits, per-graph undo and redo, state publication, and targeted refresh flags. |
| `WorkspaceComponentCommands` | Creating, inserting, expanding, and updating component instances through graph and project commands. |
| `WorkspaceFiles` | Explicit open, save, import and export. |
| `WorkspaceState` | Startup, diagnosis publication, and recovery coordination. |
| `WorkspaceExecution` | Validation memo, run settings, debounce timer, active job, pending requests, caches, and the displayed report. |
| `WorkspaceUi` | Assembly and refresh routing. Toolbar, graph panel, dock, Inspector, Use panel, Gantt, and Viewer own their respective controls. |

Startup restores the project and named workflows before building the dock from the saved panel arrangement. Once the controls are ready, state enables recovery writes, publishes validation and recovery issues, and schedules the initial Live run if enabled.

```mermaid
flowchart LR
    Restore["State restores<br/>project and workflows"] --> Build["Widget builds<br/>controls and panels"]
    Build --> Ready["State enables writes<br/>and reports issues"]
    Ready --> Live["Schedule Live run<br/>when enabled"]
```

The canvas scene indexes card bounds, ports and wires for painting and hit testing. Canvas gestures pass node IDs and ports to state commands. Build and Use share a parameter form driven by the registered algorithm. Run snapshots refresh results and update the existing Gantt rows while the step IDs stay the same. The Viewer follows a selected output or traces an input back to its producer. The desktop image Viewer decodes in a background job and discards results for a superseded selection. The demo's image value carries base64 PNG data, width and height in JSON, with a limit of 1024 pixels per side. [Image demo](../src/app/demo/imageDemo.cpp)

**Build** exposes the canvas and graph editing. **Use** displays the selected component instance's exposed controls and output while Run executes the whole active graph, including upstream steps. The per-graph `use` entry retains mode, tool, and output. Control edits share the ordinary graph history.

Host notifications such as `workspaceChanged`, `projectChanged`, `lastRunInvalidated`, `progress`, and `finished` are on the UI thread. Internal state signals can keep the UI current while the widget's public signals are blocked. The widget takes Qt parent ownership of a supplied Viewer. During teardown it detaches the view, stops and joins the run job through state destruction, and then destroys the view.

[Widget implementation](../src/workspace/ui/workflowWorkspaceWidget.cpp) · [Workspace state](../src/workspace/workspaceState.h) · [UI assembly](../src/workspace/ui/workspaceUi.cpp) · [Canvas scene](../src/workspace/ui/canvasScene.cpp) · [Parameter form](../src/workspace/ui/parameterForm.cpp) · [Host contracts](integration.md)

## Edits and recovery

```text
UI or host command -> prepare candidate project
    |-- refused -> report diagnostic
    +-- accepted -> commit state -> refresh UI -> report validation -> try recovery -> notify host
```

**Edit transaction.** A command prepares and checks a candidate before updating the retained state. A refusal leaves the project and history intact. Pure graph operations prepare node and wire edits. Commands can combine those changes with positions and selection. Reloading a graph or workspace is one undoable edit, and opening an entire project replaces its graphs and clears history. Switching graphs restores that graph's history and invalidates the displayed run. Removing an inactive graph preserves the active graph's run and history.

**Undo and refresh.** Each graph has up to 100 undo entries. A workspace-load entry can also restore selection, viewport, and panel fields changed by that load. For shared layout fields, undo and redo restore a value only when the current value matches the expected one. A graph change triggers document refresh. Selection, viewport and graph-list changes have narrower refresh paths. Replacement clears stale gestures and draft controls even when IDs match. Publication guards object lifetime and revision because a direct Qt receiver can issue a newer edit or destroy the widget.

**Explicit persistence.** The workspace file commands use Flow's bounded JSON reader and atomic complete-file writes. The reader and writer enforce a 16 MiB limit on document files. Saving a project writes graphs, components and views. Exporting a graph writes only the selected workflow. Run diagnostics can be exported separately.

**Recovery.** The standalone app uses `workspace.json` in local app data. For an isolated profile, set `SMARTFLOW_TEST_DATA_DIR`. The recovery file contains the project plus `autosaveRevision`. At startup the widget records the observed file identity. For a revisionless file it compares a fingerprint of the original bytes. Every synchronous recovery write takes a file lock, rechecks identity and commits an atomic replacement. A stale, busy or unverifiable file blocks replacement. If the file can be read but fails to parse or restore, recovery attempts to back it up to `workspace.json.unreadable`. A later write can replace it if the observed identity still matches. A failed write leaves explicit Save project available and reports a recovery warning separately from run diagnostics.

**Named workflows.** The library uses `workspace.json.workflows.json` and its own lock. An entry becomes visible to the session after the locked write succeeds. A library failure can coexist with a successful import or export. An embedded widget can omit its autosave file and work in memory.

[Edit publication](../src/workspace/workspaceEditing.cpp) · [Graph edits](../src/workspace/graphEdits.cpp) · [History](../src/workspace/workspaceHistory.cpp) · [File commands](../src/workspace/workspaceFiles.cpp) · [Recovery](../src/workspace/workspaceRecovery.cpp) · [Named workflows](../src/workspace/workspaceWorkflowLibrary.cpp)

## Validation and compilation

**Registry.** `Registry::add()` binds versioned step types and algorithms to native or Python-backed callables. Step descriptors define input and output ports and their schemas. Algorithm descriptors define defaults, parameter bounds and scheduling policy. A registered value validator can enforce a host schema. The image demo owns its image validation, while Flow uses it as a registry callback.

**Structural validation.** A saved graph has 1 to 64 nodes and up to 256 edges. Parameter JSON is bounded by nesting depth and container size. Flow checks the document shape and then checks runnable semantics against the registry. It resolves exact versions, checks parameters and endpoints, detects duplicate nodes or wires, enforces one producer per input, checks required inputs and compatible ports, and identifies cyclic connections. A proposed wire takes the narrower `wireIssue()` path and checks reachability from its destination back to its source. Whole-graph validation builds adjacency indexes and uses strongly connected components to identify cyclic edges, then emits relevant diagnostics in document order. A component instance is a vertex in the outer check. Its body gets a separate check with exposed inputs open and control overrides applied.

**Plan construction.** The compiler resolves declarations and flattens components into executable nodes and mapped wires. It overlays saved parameters on algorithm defaults and compiles source-port mappings, distinct producer counts, downstream consumers, scheduling policy and component scopes. Multiple wires from one producer count once for readiness. An invalid plan retains diagnostics. Running that plan yields a failed report with zero operations dispatched.

```text
Graph + registry -> validate and flatten -> immutable ExecutionPlan
ExecutionPlan + context + options + stop + observer [+ cache] -> run report
```

`execute()` is the one-shot API. `ExecutionPlan::run()` reuses a compiled plan across runs. `ExecutionPlanCache` keeps one plan matched by equal graph JSON and shared registry data, including output validators. A changed callable requires a new registration snapshot. Context and thread budget are per-run inputs, so changing them leaves the existing compilation reusable. The one-shot report clock includes plan construction. The compiled-plan report clock starts when the run begins.

The plan keeps its registry snapshot alive. A host still owns any objects its callbacks capture by reference. Give concurrent runs separate stop flags and mutable result caches. Coordinate shared host resources across runs since scheduler limits apply within one run.

[Registry API](../include/smartflow/stepRegistry.h) · [Validation](../src/flow/validation.cpp) · [Plan compiler](../src/flow/execution/executionPlan.cpp) · [Runner API](../include/smartflow/runner.h) · [Compiled-plan example](integration.md#reuse-a-compiled-graph)

## Scheduling and reports

**Job coordination.** The widget starts at most one background run at a time. It checks the graph, clears a previous report, and hands the worker snapshots and private copies of the plan and result caches. A run token gates progress and completion. When a job finishes, the UI coordinator adopts its caches even if the report has been superseded. Only then can queued work start. An active graph or context change invalidates the report and requests cancellation. Live updates debounce edits by 80 ms. Explicit Cancel also clears pending manual and Live requests.

**Scheduling.** Each `RunSession` owns its scheduler, report, worker events, and provisional values. Steps with no unfinished producers start ready. Sequential mode runs one operation at a time on the coordinator. Parallel mode dispatches ready operations in document order as capacity allows, using a budget of 1 to 64 and each operation's declared allowance. Non-reentrant steps serialize with each other. Matching exclusive resource names also prevent overlap. A settled producer releases its consumers when their final dependency completes. Failure marks dependent steps skipped while independent branches can finish.

**Invocation and cancellation.** An operation receives named settled inputs, effective parameters, a context snapshot, reporting callbacks, a cancellation check, and its thread allowance. Parallel operation threads queue events to the coordinator. A sequential operation can deliver its own events inline. The coordinator owns report and cache mutation and calls the observer. The widget queues observations back to the UI thread. C++ operations must poll for cancellation, and invocation callbacks must finish by the return of the operation. Worker ownership joins active threads on exceptional exits.

**Output and preview.** A step declaring `output` returns the raw value. A step declaring `outputs` returns an object keyed by port, even when it declares only one port. Flow checks the settled values against the registered declarations, including the finite value required by `number@1`. A producer can publish provisional data for inspection, and a downstream preview callback can derive a provisional view from available inputs. Preview callbacks obey resource and reentrancy rules. Only settled outputs unblock normal downstream execution.

**Report.** `phase` describes the run. `nodes` carries per-step status, timings, fractions, and reasons. `outputs` carries primary outputs and `values` carries settled values by named port. The report also includes diagnostics, counts and component scopes. The preview fields are separate from `values`. Gantt reads the ready, start, and finish timings.

**Result cache.** The cache key combines the flattened step ID, step type and algorithm identities, output declarations, effective parameters, settled inputs, and full context. Every hit passes the current output validation. An invalid hit is dropped and recomputed. The cache keeps up to 256 values and uses deterministic hash-order eviction. Progress, previews and failures contribute no cache entries. Hosts supply changing external input identity through context and bump algorithm versions when behavior changes.

[Workspace run lifecycle](../src/workspace/workspaceExecution.cpp) · [Session](../src/flow/execution/runSession.cpp) · [Scheduler](../src/flow/execution/runScheduler.cpp) · [Preview handling](../src/flow/execution/runPreviews.cpp) · [Report](../src/flow/execution/runnerReport.cpp) · [Cache](../src/flow/execution/resultCache.cpp)

## Python boundary

**Python as a host.** `smartflow.Registry.register()` binds metadata to an importable, named module-level function. `Registry.run()` starts `smartflow-run.exe` synchronously. The runner reads a UTF-8 JSON object on stdin with either `graph` or `project`. A project request uses `graphId` to select a graph and defaults to the active graph. Optional fields include `steps`, `context`, `interpreter` and `options`. The CLI assembles a registry and calls Flow. A completed runner request writes a run report to stdout and exits 0, even for an execution failure in the report. Request errors are reported on stderr with exit status 2. The SDK raises `RuntimeError` on runner failure.

**Python as an operation.** Flow invokes the C++ adapter registered for the node. That adapter launches the configured interpreter with `-I -X utf8 -u`, the worker script, a trusted module path and function name. It sends one JSON object with `inputs`, `params`, and `context`. The worker loads the registered module, checks its origin on reuse and supports imports relative to the package. The selected function receives the three dictionaries.

```text
Host SDK ---- one JSON request ----> C++ runner ----> Flow
Host SDK <----- run report --------- C++ runner <---- Flow

Flow operation -- inputs / params / context --> Python worker
Flow operation <-- preview / progress / value -- Python worker
```

**Events and errors.** The worker sends line-delimited JSON on stdout. A regular function returns the final value. A generator can yield provisional values or `smartflow.Progress` updates and return its final value. Worker exceptions and unsuccessful exits fail the step. The bridge keeps up to 4 KiB of stderr and falls back to exit status and code if stderr is empty. A missing terminal value is an invalid response. Cancellation terminates the child. Parallel runs can have several independent Python workers in flight.

**Authority and deployment.** A saved graph selects registered IDs and versions. The trusted host supplies the interpreter, file path and entry point. The child process isolates process lifetime, and the registered code runs with the interpreter's OS permissions. The desktop demo uses the packaged interpreter under `libexec/python/`. SDK-registered functions use the Python host's interpreter. CMake stages the selected runtime, including matching standard-library source and bytecode. The SDK, worker and registered operations are installed outside the standard-library ZIP.

[Python SDK](../python/smartflow/__init__.py) · [Runner request](../src/app/runner/runnerRequest.cpp) · [Runtime paths](../src/runtime/runtime.cpp) · [C++ bridge](../src/flow/pythonOperation.cpp) · [Worker](../python/smartflow/worker.py) · [Packaging](../cmake/package_python.py)

## Components

A reusable component contains a body graph and an explicit interface. Input and output mappings name an exposed ID, a body node and a port. Control mappings name an exposed ID, a body node and a declared parameter. An exposed input has no producer inside the body. The body contains ordinary nodes, with nesting rejected by validation.

An instance is a graph node with the reserved step type `smartflow.component` version 1. Its algorithm identifies the exact component version. Its `params` carry the exposed controls and its `component` field embeds the whole definition. The project library supports discovery and updates. The embedding keeps an existing instance runnable when moved into a graph without that library. Library versions are exact, and an update requires a higher compatible version for wired ports.

**Authoring path.** `componentCandidates()` lists interfaces for selected nodes. `makeComponent()` validates a definition. `collapsed()` replaces the selected subgraph with one instance and rewires supported external connections, rejecting a cycle through the collapsed node. The reverse `expanded()` applies current control values to the restored steps, remaps wires and refuses an unmappable connection. Each graph transform is one undoable operation. Undoing creation leaves the saved library entry available.

**Execution path.** Validation checks the instance's declared identity, its embedded definition and the availability of the inner registrations. The plan applies control overrides and flattens runnable steps to stable `instance.node` IDs. It uses a deterministic shortened ID when that name exceeds 80 characters. Wires that crossed the instance boundary now connect to the mapped inner ports. The plan tracks scopes for the report. Each inner step has its own status, timings, and cache entry. `InstanceSummary` combines the inner step reports using the documented status precedence in the report builder. The outer node projects exposed provisional and settled ports separately.

```text
Saved graph:      source(7) -> tool[Scale twice] -> exposed number
Execution plan:   source(7) -> tool.first(21) -> tool.second(42)
Report:           values for the inner steps and exposed value 42 on tool
```

[Component API](../include/smartflow/component.h) · [Graph transforms](../src/flow/component.cpp) · [Definition checks](../src/flow/componentDefinition.cpp) · [Flattening](../src/flow/graphFlattening.cpp) · [Workspace component commands](../src/workspace/workspaceComponentCommands.cpp) · [Scale twice example](../examples/component.project.json)

## Build and verification

| Boundary | Build or verification path |
| --- | --- |
| Headless C++ | `SmartFlow::Flow` links Qt Core. The external package can request `COMPONENTS Flow` without Qt Widgets. |
| Embedded Qt | `SmartFlow::WorkflowWorkspaceWidget` adds the Widgets and Concurrent dependencies. Internal `WorkspaceStateObjects` compile separately from the UI and are included in the widget library. |
| Installed app and runner | The install prefix contains the executables, private Python runtime, SDK, examples, headers, libraries, and CMake package. The desktop deployment includes the Qt runtime and platform plugin. |
| Core tests | Validate graph shape, components, execution, failure propagation, preview and cache behavior. |
| Workspace tests | `workspace-state` checks startup, recovery and graph edits without widgets. The area-based `workspace` suite exercises Qt edits, undo, recovery, run transitions and widget lifetime offscreen. The installed desktop journey exercises native interaction. |
| Python and SDK tests | Exercise the CLI and worker transport, check public headers and module boundaries, and verify installed consumers. |

Keep a consistent Windows x64 MSVC and Qt ABI between the SDK and its native host. The flow library can be used headlessly. The desktop executable additionally needs the Qt platform plugin. For build, install, and external-host commands, use the repository README and integration guide.

Current design choices include synchronous recovery writes and fresh Python workers with JSON pipes. The repository records measured local Windows behavior, including the cost of large documents and repeated worker launch. Consult the verification report for the exact checkpoints, test environments and coverage. Platform behavior beyond the recorded Windows runs remains unverified there.

[CMake targets and installation](../CMakeLists.txt) · [Build commands](../README.md#build-and-launch-on-windows) · [External host guide](integration.md) · [Verification report](verification.md) · [Measured decisions](roadmap.md#final-architecture-review) · [Source provenance](provenance.md)

## Source reading order

| Question | Start in the code |
| --- | --- |
| Where does the widget come from? | Follow desktop startup to the public widget constructor, then the state and UI assembly. [Desktop app](../src/app/desktop/desktopApplication.cpp) · [Widget](../src/workspace/ui/workflowWorkspaceWidget.cpp) · [UI assembly](../src/workspace/ui/workspaceUi.cpp) |
| What does pressing Run do? | Follow `WorkspaceExecution::begin()`, plan construction, then `ExecutionPlan::run()`. [Workspace execution](../src/workspace/workspaceExecution.cpp) · [Plan](../src/flow/execution/executionPlan.cpp) · [Runner](../src/flow/execution/runner.cpp) |
| Where do wired values go? | Find `RunSession::run()` for gathering settled inputs and `RunScheduler::settle()` for releasing consumers. [Session](../src/flow/execution/runSession.cpp) · [Scheduler](../src/flow/execution/runScheduler.cpp) |
| Where is the project changed? | Follow an inspector edit into `WorkspaceEditing::updateNode()`, then publication and recovery. [Inspector](../src/workspace/ui/inspection.cpp) · [Edit commands](../src/workspace/workspaceEditing.cpp) · [Recovery](../src/workspace/workspaceRecovery.cpp) |
| Where is a Python result converted back? | Follow the C++ adapter through `worker.py`, then final output checks in the execution session. [Bridge](../src/flow/pythonOperation.cpp) · [Worker](../python/smartflow/worker.py) · [Session](../src/flow/execution/runSession.cpp) |
| How does a component become runnable? | Read `flattenGraph()` and follow the scopes into plan construction and the report. [Flattening](../src/flow/graphFlattening.cpp) · [Plan](../src/flow/execution/executionPlan.cpp) · [Report](../src/flow/execution/runnerReport.cpp) |
