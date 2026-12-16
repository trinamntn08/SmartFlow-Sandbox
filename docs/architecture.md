# SmartFlow Sandbox: system design and architecture

This document describes the standalone application, the embeddable editor and the shared Flow library through the December 16 workspace follow-up. Flow retains version-1 documents and reusable execution plans. The editor builds a private state target and an exported Qt widget library. Headless C++ hosts consume Flow with Qt Core alone. [Refactoring history](roadmap.md#resume) · [Workspace follow-up](agents/workspace-follow-up.md) · [Windows verification](verification.md#workspace-refactor-follow-up-2026-12-16)

## 1. Executive overview

SmartFlow Sandbox is a native Qt application for editing and running directed workflows. A workflow contains steps connected by typed ports. Users can change parameters and implementations, inspect results and execution timing, and package steps into reusable components. The default example sends 7 through a Python multiplication step with factor 3 and displays 21. The Image contours preset demonstrates grayscale, blur, thresholding and contour detection on a sample or a user-selected image. Hosts can supply their own operations, context, Viewer and Results widgets. [README](../README.md), [host integration](integration.md)

There are three principal entry points:

- **Standalone desktop** starts Qt in [main.cpp](../src/app/desktop/main.cpp). The application owns its identity, command-line options, recovery paths, and window lifecycle. The demo supplies the example workflows, operation registry, and Viewer when the application creates its workspace. [Application startup](../src/app/desktop/desktopApplication.cpp) · [Startup options](../src/app/desktop/desktopOptions.cpp) · [Demo workspace](../src/app/demo/desktopDemo.cpp)
- **Embedded C++:** a Qt application constructs `smartflow::WorkflowWorkspaceWidget` with a registry and options, or calls the headless Flow API. See [workflowWorkspaceWidget.h](../include/smartflow/workflowWorkspaceWidget.h) and [the external host example](../examples/qt-host/main.cpp).
- **Python host** uses `smartflow.Registry` to register Python functions and invoke `smartflow-run`. The runner reads a JSON request, calls the shared C++ engine, and writes the run report. [Python example](../examples/python_host.py) · [Runner entry point](../src/app/runner/main.cpp) · [Request handling](../src/app/runner/runnerRequest.cpp)

Source files are grouped by their role and existing build target:

```text
src/
  flow/           Graphs, components, validation, registry and the Python bridge
    execution/    Plans, run sessions, scheduling, reports and result reuse
    persistence/  JSON files, workspaces, projects and component libraries
  runtime/        Application paths and trusted Python registrations
  workspace/      State, editing, run coordination and recovery
    ui/           Main workspace widget, layout, canvas and panels
  app/
    desktop/      Desktop entry point and Viewer
    runner/       Command-line entry point
    demo/         Shared example operations and desktop demo setup
```

The public entry headers are in `include/smartflow/`. Application icons and the Windows resource file live in `resources/`. Workspace modules share private state, and Flow modules contain the graph model, validation, execution, and Python integration.

Production C++ filenames use lower camel case, such as `workspaceFiles.cpp`. Each production `.cpp` includes its matching header first, except the desktop and runner `main.cpp` entry points. The matching header declares the module's types or functions. CMake ships the declarations needed by the SDK alongside the public entry headers. Run `python tools/check_cpp_headers.py` to check the convention. CTest runs the same check.

The system is local: editing and running the demo require no network service. Python operations execute in child processes, but the process boundary is an execution and transport boundary, not a claim that arbitrary Python code is sandboxed. The host's registry supplies executable paths and functions. [README](../README.md), [Python bridge](../src/flow/pythonOperation.cpp)

## 2. High-level architecture

```mermaid
flowchart LR
    User[Workflow user] --> Desktop[Standalone Qt application]
    QtHost[C++ Qt host] --> Editor[Embedded Editor widget]
    CppHost[Headless C++ host] --> Engine[Flow model and execution engine]
    PyHost[Python host] --> SDK[Python SDK]
    Desktop --> Editor
    Editor --> Engine
    SDK -->|JSON request and report| Runner[smartflow-run process]
    Runner --> Runtime[Trusted Python registrations and paths]
    Desktop --> Runtime
    Desktop --> Demo[Number and image operations]
    Runner --> Demo
    Runner --> Engine
    Engine --> Native[Native callable]
    Engine -->|JSON input and events| Worker[Fresh Python worker per invocation]
    Editor <--> Files[Local project and recovery files]
    QtHost --> Custom[Host operations and widgets]
    Custom --> Editor
```

```mermaid
flowchart TB
    App[Standalone app / embedded host] --> Widget[WorkflowWorkspaceWidget]
    Widget --> UI[Shell, canvas, dock, inspector and run settings]
    Widget --> State[Workspace state and commands]
    UI -->|Edit and run requests| State
    State -->|State signals through the widget| UI
    State --> Model[Flow document and component model]
    State --> Checks[Editor validation]
    State --> Coordinator[Workspace execution coordinator]
    Coordinator --> Exec[Flow execution API]
    State --> Storage[File and recovery handling]
    CLI[smartflow-run] --> Model
    CLI --> Exec
    Exec --> Compiler[Plan compiler]
    Checks --> Validation[Indexed graph validation]
    Compiler --> Validation
    Validation --> Model
    Validation --> Registry[Registry and implementations]
    Compiler --> Plan[Reusable immutable plan]
    Registry --> Plan
    Plan --> Run[New run session]
    Run --> Results[Settled result cache]
    Run --> Reports[Reports and instance projections]
    Run --> Previews[Provisional ports and previews]
    Run --> Scheduler[Readiness and resource limits]
    Scheduler --> Workers[Operation workers and event queue]
    Workers --> Native[Native callable]
    Workers --> Bridge[Python operation bridge]
    Bridge --> Worker[Python worker and trusted module]
    SDK[Python SDK] --> CLI
```

The `Flow` static library links Qt Core. It contains document operations, validation, execution and the Python bridge. Headless C++ hosts can request the `Flow` package component without discovering Qt Gui, Widgets or Concurrent. The `WorkflowWorkspaceWidget` library adds Qt Widgets and uses Qt Concurrent to run Flow jobs off the UI thread. Its package component also loads Flow. [CMake targets](../CMakeLists.txt) · [Package configuration](../cmake/SmartFlowConfig.cmake.in)

The applications build their registries at startup. [Runtime](../src/runtime/runtime.cpp) locates the installed interpreter and worker and binds functions from trusted host registrations. [Desktop setup](../src/app/demo/desktopDemo.cpp) selects the sample number and image operations. The [CLI](../src/app/runner/runnerRequest.cpp) adds the number steps first, then the host registrations and finally any missing image steps. A host can replace an image contract without changing an imported graph. The SDK libraries have no dependency on the application registry or the example files.

The model is retained as Qt JSON objects rather than a database. The editor coordinates a current project and active workspace; the runner takes graph, registry, context, cancellation state, observer, and optional cache as arguments. Python access adds a CLI process between the host and runner, and each Python operation adds a worker process. See [flow.h](../include/smartflow/flow.h), [workspaceState.h](../src/workspace/workspaceState.h), and [Python SDK](../python/smartflow/__init__.py).

## 3. Core domain and data model

| Concept | Meaning |
| --- | --- |
| Graph | Version-1 JSON object with an ID, nodes and directed edges. |
| Node | Stable instance ID plus versioned contract and algorithm references and saved parameters. |
| Contract | Registered description of input schemas and one or more output port schemas. Inputs can be optional. |
| Algorithm | Registered implementation of a contract, with parameter definitions and an optional execution policy. |
| Edge | Connection from a named output endpoint to a named input endpoint. Validation checks endpoints, compatibility and cycles. |
| Context | Host-provided JSON object passed to invocations; it must identify external inputs that affect results. |
| Workspace | A graph plus view state such as positions, selection, viewport and panel layout. |
| Project | Version-1 wrapper with one or more graphs, a component library, an active graph, per-graph view state and shared panel layout. |

Graph operations delegate structural checks to `GraphView`. The persistence code reads bounded JSON, normalizes workspace views and writes whole files atomically. `readProject` also wraps a graph or workspace as a project. Graph and project objects retain unknown keys. Workspace normalization keeps opaque fields in the viewport and in positions for surviving node IDs. Unavailable registrations stay in saved documents and produce diagnostics before execution. Structural parse errors leave the retained editor project intact. [Graph view](../src/flow/graphView.cpp) · [JSON limits](../src/flow/persistence/jsonFile.cpp) · [Workspace persistence](../src/flow/persistence/workspaceData.cpp) · [Project persistence](../src/flow/persistence/project.cpp) · [Validation](../src/flow/validation.cpp)

Flow reads version-1 JSON into a private [graph view](../src/flow/graphView.h). It preserves the original graph and node objects, including unknown fields, and exposes ordered nodes and edges. An index returns the first matching node, so duplicate IDs remain visible to validation. [Typed endpoints and references](../src/flow/graphTypes.h) carry node IDs, ports and 64-bit versions. [Step descriptors](../src/flow/stepDescriptors.h) interpret port declarations, parameter defaults and bounds, and scheduling policies. None of these private views defines a new file format.

For object-oriented host code, [WorkspaceData](../include/smartflow/workspaceData.h) owns a normalized workspace, [Component](../include/smartflow/component.h) owns a component definition, and [Project](../include/smartflow/project.h) owns a project and applies graph and component changes. Their methods use the same version-1 operations as the existing functions. A component can retain an unavailable or invalid definition for inspection. Adding it to a project uses the existing validation. Failed workspace or project changes leave the object unchanged.

For example, the following is a compact, valid transcription of [number.graph.json](../examples/number.graph.json):

```json
{
  "schemaVersion": 1,
  "id": "number-scale",
  "nodes": [
    {"id": "source", "contract": {"id": "number.source", "version": 1},
     "algorithm": {"id": "constant", "version": 1}, "params": {"value": 7}},
    {"id": "scale", "contract": {"id": "number.scale", "version": 1},
     "algorithm": {"id": "multiply-python", "version": 1}, "params": {"factor": 3}}
  ],
  "edges": [{"from": {"node": "source", "port": "number"},
             "to": {"node": "scale", "port": "number"}}]
}
```

The edge routes the source's `number` output to the scale step's `number` input; metadata and implementations for those references come from the registry, not executable paths in the graph. [src/app/demo/demo.cpp](../src/app/demo/demo.cpp)

A component definition contains its own graph and lists exposed inputs, outputs, and controls. A `smartflow.component` node embeds the entire definition, uses the component ID/version as its algorithm reference, and stores control overrides in its parameters. Thus an instance can execute without its original project library. Components cannot contain component instances. During execution `flattened()` creates ordinary inner steps, normally named `instance.node`, and a scope mapping. When the combined ID exceeds 80 characters, it uses a deterministic `c.<hash>` ID. Exposed connections and overrides are mapped onto the inner graph. [component.cpp](../src/flow/component.cpp), [component.h](../include/smartflow/component.h), [example definition](../examples/scale-twice.component.json)

Reference version-1 graphs and workspaces come from the SmartSmash behavioral reference. Project and component formats are this repository's own; the sandbox does not read the native reference's component files. [PROVENANCE](provenance.md)

## 4. Detailed subsystem design

### Editor and interactions

`WorkflowWorkspaceWidget` is a `QWidget` declared in [src/workspace/ui/workflowWorkspaceWidget.h](../src/workspace/ui/workflowWorkspaceWidget.h). Hosts, the app and the tests include the public [workflowWorkspaceWidget.h](../include/smartflow/workflowWorkspaceWidget.h), which forwards to it; the installed SDK carries a copy under `smartflow/detail/`. `WorkspaceState` holds the project, active workspace, history, recovery and run state. It owns `WorkspaceEditing` for graph changes, `WorkspaceComponentCommands` for components, `WorkspaceFiles` for files and recovery, and `WorkspaceExecution` for runs. Commands publish notifications through `WorkspaceState` signals, which the editor forwards to its public Qt signals. [workflowWorkspaceWidget.cpp](../src/workspace/ui/workflowWorkspaceWidget.cpp), [workspaceState.h](../src/workspace/workspaceState.h)

The widget's private implementation owns both `WorkspaceState` and `WorkspaceUi`. It projects the nonvisual startup options into `WorkspaceStartup`. The state compiles in the private `WorkspaceStateObjects` target with Flow, Qt Core and Qt Concurrent. Its objects are included in the exported widget library. Internal state signals update the controls synchronously, including when a host blocks the widget's public signals. On teardown, the widget detaches the view, destroys the state and joins its worker, then destroys the view. Qt destroys the child widgets afterward. [Widget implementation](../src/workspace/ui/workflowWorkspaceWidget.cpp) · [Workspace state](../src/workspace/workspaceState.h) · [Build targets](../CMakeLists.txt)

Within `WorkspaceState`, `ProjectState` exposes the project and active workspace through read-only accessors. Commands report refusals with a diagnostic and can return the reason to the initiating dialog. A separate `WorkspaceHistory` owns the undo and redo stacks. Recovery and the named workflow library have separate lifetimes and file locks. `WorkspaceExecution` owns the current job, timer, pending requests, settings, caches and displayed report. Within `WorkspaceUi`, `WorkspaceWidgets` holds references to the controls, and each UI module keeps what it last displayed. The coordinator accepts progress only from the current generation and asks the view to refresh. The UI chooses file paths and passes them to `WorkspaceFiles`. [workspaceState.h](../src/workspace/workspaceState.h), [workspaceExecution.cpp](../src/workspace/workspaceExecution.cpp), [workspaceFiles.cpp](../src/workspace/workspaceFiles.cpp)

`WorkspaceLayout` builds the shell and menus. `WorkspaceDock` arranges the supplied panels, and `WorkspaceRunSettings` owns the scheduling popup and controls. `CanvasWidget` draws the graph and handles pointer and keyboard edits. The inspector builds parameter editors, while the Gantt module renders execution timelines from runner reports. Component menus, dialogs and the Use panel each have their own implementation. [Shell](../src/workspace/ui/workspaceLayout.cpp) · [Dock](../src/workspace/ui/workspaceDock.cpp) · [Run settings](../src/workspace/ui/workspaceRunSettings.cpp) · [Canvas](../src/workspace/ui/canvasWidget.cpp) · [Inspector](../src/workspace/ui/inspection.cpp) · [Gantt](../src/workspace/ui/gantt.cpp)

Build mode exposes graph editing. Use mode presents an instance's exposed controls and output while running the whole active graph, including its upstream steps. The per-graph `use` view key stores mode, tool and output; edits to controls use the same graph history. Host-provided viewer and results widgets become Qt children of the editor. [Integration guide](integration.md)

### Editing and validation

`WorkspaceEditing::load` checks replacement data before applying it. Loading a graph or workspace replaces the active graph as one undoable edit. Loading a project replaces all graphs and clears history. Each graph keeps up to 100 undo entries. Ordinary edits record changed graph data and node positions. A workspace replacement also records changed selection, viewport and layout fields it applied. Undo or redo restores a shared layout field only if its current value matches the expected value in the history entry. The editor prepares the destination before moving the entry between stacks. Switching graphs exchanges histories and clears the displayed run. Removing an inactive graph drops only that graph's history and preserves the active run and editor draft. Collapse and expansion each form one undoable edit. Library and graph-list changes are tracked outside graph history. [Editing](../src/workspace/workspaceEditing.cpp) · [History](../src/workspace/workspaceHistory.cpp) · [Component commands](../src/workspace/workspaceComponentCommands.cpp)

The inspector, canvas and edit commands compare connections by node ID and port and algorithms by ID and exact version. Re-selecting a logical connection keeps its annotations. An edit that addresses a duplicate node ID is refused while the graph remains available for inspection or export. Replacing the document clears armed wires and captured gestures even when the new graph uses the same IDs. [Typed references](../src/flow/graphTypes.h) · [Canvas](../src/workspace/ui/canvasWidget.cpp) · [Inspector](../src/workspace/ui/inspection.cpp)

`wireIssue()` checks a proposed connection before it is applied. It tests the two ports and searches downstream from the destination for a path back to the source. Full validation indexes incoming and outgoing edges and the first producer of each input. A pair of traversals assigns strongly connected components. An edge within one such group participates in a cycle. The validator visits edges in document order when producing diagnostics, regardless of traversal order. A component instance counts as one node in the outer graph. Its body gets a separate check with exposed inputs open and control overrides applied. [Connections](../src/flow/graphView.cpp) · [Validation](../src/flow/validation.cpp)

The widget owns a fixed registry snapshot. [WorkspaceExecution](../src/workspace/workspaceExecution.cpp) retains the last graph and its validation message, including an empty message on success. A refresh or a run request compares the active graph with that snapshot. Selection, viewport, panels and run context live outside the graph. They can reuse this check. Graph edits and switches replace the entry on the next check. Proposed wires still use their own port and reachability check.

`WorkspaceChanges` tells `WorkspaceUi` which panels to refresh. Selection updates the inspector, component actions and Gantt selection. Panning and zooming update the canvas and zoom readout. Layout changes rearrange panels. Full document replacement refreshes all of these and clears any unfinished canvas interaction. A graph-list-only change updates the graph menu. Run progress updates the displayed results and timeline without recreating the parameter editors. When Enter commits a parameter and the inspector rebuilds, the corresponding editor regains focus. Leaving a field by clicking elsewhere keeps the new focus destination. [Workspace change flags](../src/workspace/workspaceChanges.h) · [UI refresh](../src/workspace/ui/workspaceUi.cpp)

### Persistence and recovery

`WorkspaceFiles` coordinates explicit open, save, import and export. The standalone app places its recovery file in the local application data folder. Startup restores the project first, then loads named workflows from a separate file. The editor checks an imported graph before opening it. If the optional named-library write fails, the graph remains open with a diagnostic. When exporting, the graph file can succeed independently of naming it in the library. A file-backed library publishes an entry to the session after the locked write succeeds. An embedded editor can omit the recovery path to keep the project and library in memory. [File commands](../src/workspace/workspaceFiles.cpp) · [Workflow library](../src/workspace/workspaceWorkflowLibrary.cpp)

`WorkspaceRecovery` accepts current projects and earlier version-1 workspaces. It attempts an atomic `.unreadable` backup of the original bytes if parsing or migration fails. A failed or oversized read leaves the existing backup untouched. Recovery writes are synchronous after initialization. Under a `QLockFile`, recovery checks whether the file still exists as expected and compares the stored revision with the last one seen by this window. Legacy or malformed files without a revision use a SHA-256 digest of the bytes read at startup. The JSON reader caps the read at 16 MiB. A mismatch or an unverifiable file blocks the write. The window advances its revision only after the atomic write succeeds. The editor keeps the recovery warning separate from library, validation and run diagnostics. Context changes and runs can update those diagnostics while the recovery warning stays visible until a successful recovery write. Explicit save remains available after a recovery failure. [Recovery](../src/workspace/workspaceRecovery.cpp) · [JSON size limit](../src/flow/persistence/jsonFile.cpp) · [Banner state](../src/workspace/ui/workspaceUi.cpp) · [Recovery measurements](roadmap.md#recovery-decision-after-the-workspace-changes)

### Registry and execution

[`Registry::add`](../src/flow/stepRegistry.cpp) binds a contract to algorithms and C++ callables. The [plan compiler](../src/flow/execution/executionPlan.cpp) takes a graph and registry snapshot. It validates the graph, flattens components with their control overrides, resolves each implementation and combines defaults with saved parameters. The resulting immutable steps record source ports, dependencies, consumers and resource policies. Component scopes map flattened IDs back to the original graph. Invalid plans retain diagnostics and run no operations.

The public runner API offers `execute()` for a single graph and `ExecutionPlan::run()` for repeated use. The runner snapshots context before the first observer notification and uses that copy for operations, previews and cache lookups. Sequential operations run on the calling thread. Parallel operations run on worker threads subject to the 1–64 thread budget, thread demand, reentrancy and exclusive resources. The coordinating thread owns report and cache updates and observer calls. [Runner API](../include/smartflow/runner.h) · [Runner](../src/flow/execution/runner.cpp) · [Plan lifetime](integration.md#reuse-a-compiled-graph)

[ResultCache](../src/flow/execution/resultCache.cpp) hashes the flattened step ID, contract and algorithm IDs and versions, effective parameters, output declarations, settled inputs and full context. Hosts version their implementations and identify external state in context. Both fresh and cached values pass the same port and schema checks. A rejected cache hit is removed before the step runs again. Flow enforces finite numeric outputs. The demo supplies the image validator, keeping image decoding out of Flow. [Registry](../src/flow/stepRegistry.cpp) · [Host cache contract](integration.md#result-cache-identity)

The editor keeps one [compiled plan](../src/flow/execution/executionPlan.cpp) and up to 256 [settled results](../src/flow/execution/resultCache.h). The plan matches an equal graph and the same registry snapshot. Registrations and validators are held in implicitly shared maps. Adding an entry detaches the changed map and prevents a match. Changing only context or thread budget leaves the plan reusable. Context still affects the result cache.

[Editor execution](../src/workspace/workspaceExecution.cpp) gives each job private copies of both caches. The worker prepares its plan off the UI thread. The editor adopts the caches on completion, retaining evictions and completed work even when a newer edit has superseded the report. The next job waits for that handoff and checks the graph again.

[RunSession](../src/flow/execution/runSession.cpp) holds the mutable state for a single execution. Step readiness, the event queue, cancellation and provisional values stay local to the session. In parallel mode workers post progress, previews and terminal events to the coordinator. In sequential mode operations on the coordinator can deliver updates inline.

[RunScheduler](../src/flow/execution/runScheduler.cpp) tracks how many distinct producers each step still needs. It scans ready steps in document order, reserves thread capacity and exclusive resources while an operation runs, and releases them on completion or failure. A failed step skips its consumers, leaving independent branches eligible. A cache hit can make an earlier step ready, so scheduling resumes at the start of the sequence.

[RunWorkers](../src/flow/execution/runWorkers.cpp) owns the operation threads and the event queue. A sequential operation can post from another thread while its invocation is active. The coordinator drains those queued events before settling the step. On an exceptional exit the worker owner signals cancellation and joins outstanding threads while the run state and callback context are still alive.

[RunnerReport](../src/flow/execution/runnerReport.cpp) builds the observed snapshots and terminal report for one run. It records phase, step status and timing, progress, diagnostics, primary `outputs` and port-level `values`. The plan supplies the mapping from flattened steps to component instances. Each snapshot summarizes inner steps and maps provisional and settled values to the instance's exposed ports. A preview failure retracts the provisional view. A failed operation skips consumers while unrelated branches finish.

### Native and Python operations

The packager uses the selected CPython interpreter to compile the private standard library. The ZIP pairs each source with its compiled bytecode. CMake keys the stage by interpreter path, version and recipe. Changing the interpreter assembles a complete runtime before replacing the stage that the executable uses. Deploy a different Python version into a fresh install prefix. The SDK, worker and registered operations live outside the ZIP. [Packager](../cmake/package_python.py) · [Build rules](../CMakeLists.txt) · [Worker measurements](roadmap.md#python-worker-decision)

An `Invocation` supplies inputs, effective parameters, context, cancellation, progress, publication and a thread allowance. Native operations must poll cancellation during long work. The invocation and callbacks must not outlive the operation. [stepRegistry.h](../include/smartflow/stepRegistry.h), [Integration guide](integration.md)

`pythonOperation` starts a fresh `QProcess` for each invocation with the configured interpreter, isolated mode (`-I`), UTF-8 mode and the worker script. It sends one JSON request on stdin and reads line-delimited JSON progress, preview and final-value messages. For a registered `.py` module, the worker loads source from the trusted path and supports imports relative to its package. If the worker already imported that module, it verifies the origin before reusing it. It then calls the named function with three dictionaries. A generator can yield previews or `smartflow.Progress` and return a final value. Exceptions cause a process failure and are reported by the runner. On cancellation the bridge kills the child. [Python bridge](../src/flow/pythonOperation.cpp) · [Worker source loader](../python/smartflow/worker.py) · [Python host contract](integration.md#register-and-execute-a-python-step)

### Host interfaces

C++ hosts supply a registry, initial workflow data and optional context and widgets in `WorkflowWorkspaceWidgetOptions`, then use signals and methods to control the editor. Headless hosts call Flow functions directly. The Python SDK verifies that registered functions are named module-level functions, serializes their module paths and descriptors, and synchronously invokes `smartflow-run`; the CLI constructs a registry and invokes the same native runner. [workflowWorkspaceWidget.h](../include/smartflow/workflowWorkspaceWidget.h), [Python SDK](../python/smartflow/__init__.py), [src/app/runner/main.cpp](../src/app/runner/main.cpp)

## 5. Runtime behavior and data flows

### Open, edit, save and recover

```mermaid
sequenceDiagram
    actor User
    participant Editor
    participant Model as Workspace model
    participant Disk as Local files
    User->>Editor: Open project / graph / workspace
    Editor->>Disk: Read JSON
    Editor->>Model: Parse and validate structure
    Model-->>Editor: Project or active workspace
    Editor->>Editor: Publish project and active workspace together
    User->>Editor: Edit graph or view
    Editor->>Model: Prepare replacement document
    alt Accepted
        Editor->>Editor: Update history and publish both views of the document
        opt Recovery enabled
            Editor->>Disk: Lock, check revision, atomic recovery write
        end
        Editor-->>User: Report accepted change and any save warning
    else Rejected
        Editor-->>User: Explain refusal, keep document and history
    end
    User->>Editor: Save project
    Editor->>Disk: Write project JSON
    Note over Editor,Disk: Later startup reads recovery and retains invalid data when possible
```

`WorkspaceEditing` prepares a `WorkspaceDocument` containing the project and its active workspace. A refused edit leaves both intact. On success, the editor publishes the pair, refreshes the UI and attempts recovery before emitting document changes to hosts. At startup, the editor builds the header and file actions, restores the project and named workflows, then builds the dock with the restored layout. A direct host callback may edit the document again or destroy the editor. Publication checks the widget lifetime and the revision for each pending signal before continuing. A stale revision prevents a recovery overwrite. Explicit save lets a stale window keep its work elsewhere. [Editing](../src/workspace/workspaceEditing.cpp) · [File commands](../src/workspace/workspaceFiles.cpp) · [Startup layout](../src/workspace/ui/workspaceLayout.cpp)

### Validate and run

```mermaid
sequenceDiagram
    actor User
    participant UI as Editor UI thread
    participant Coord as Runner coordinator
    participant Steps as Operation thread(s)
    User->>UI: Run pipeline
    UI->>UI: Check cached diagnostics and snapshot graph, registry, context
    opt Previous run report is visible
        UI->>UI: Clear report and deliver lastRunInvalidated
    end
    UI->>Coord: Start QtConcurrent job with private caches
    alt Graph and registration snapshot match
        Coord->>Coord: Reuse immutable execution plan
    else First run or changed graph or registry
        Coord->>Coord: Validate, flatten and compile
    end
    Coord->>Coord: Start fresh run and check settled results
    Coord->>Steps: Invoke ready operations under policy
    Steps-->>Coord: Progress, previews and terminal events
    Coord-->>UI: Queue report snapshots
    UI-->>User: Update panels and emit signals
    Coord-->>UI: Return caches and final report
    UI->>UI: Adopt caches and discard superseded reports
```

In Sequential mode the coordinator invokes each step. Parallel mode uses separate operation threads. The editor delivers worker snapshots on the UI thread. A replacement, graph edit or input change clears the displayed report and requests cancellation of superseded work. Direct receivers of `lastRunInvalidated()` can read an empty report before replacement progress arrives, including when a receiver processes nested Qt events. Manual and Live requests can wait for the current worker to finish, with manual requests taking priority. An active-graph switch or document replacement withdraws a manual request for the previous document. Live changes debounce for 80 ms. User cancellation clears queued requests, and later edits can schedule new Live work. Teardown stops the timer and joins an active worker before releasing its callback context. [Workspace execution](../src/workspace/workspaceExecution.cpp) · [Runner](../src/flow/execution/runner.cpp)

Progress advances in increments of at least one percent. [RunPreviews](../src/flow/execution/runPreviews.cpp) tracks provisional outputs from running steps separately from values derived by lightweight preview callbacks. A failed preview retracts dependent values. When a producer settles, old derived values can remain visible until replaced, but no longer feed new calculations. Final operations consume settled inputs only. Native callbacks must cooperate with cancellation. The [editor coordinator](../src/workspace/workspaceExecution.cpp) waits for jobs on shutdown.

### Python step

```mermaid
sequenceDiagram
    participant Host as Python host (optional)
    participant CLI as smartflow-run (optional)
    participant Runner as C++ runner
    participant Bridge as Python operation
    participant Worker as Python worker process
    Host->>CLI: JSON request including trusted registrations
    CLI->>Runner: execute(graph, registry, context)
    Runner->>Bridge: Invocation
    Bridge->>Worker: Start interpreter and send JSON on stdin
    Worker->>Worker: Import registered module and call function
    Worker-->>Bridge: JSON lines: preview / progress / value
    Bridge-->>Runner: Publish events and return value
    Runner-->>CLI: Run report
    CLI-->>Host: JSON report
```

The CLI hops apply to the Python SDK. A C++ host can register the bridge directly. Worker stdout carries the protocol, and the worker redirects operation stdout to stderr. Requests and events carry UTF-8 JSON. On failure, the adapter retains a bounded stderr tail or reports the process exit status and code. [Worker](../python/smartflow/worker.py) · [Python SDK](../python/smartflow/__init__.py) · [Python bridge](../src/flow/pythonOperation.cpp)

### Component creation and execution

```mermaid
sequenceDiagram
    actor User
    participant Editor
    participant Components as Component functions
    participant Runner
    User->>Editor: Select steps and expose interface
    Editor->>Components: componentCandidates / makeComponent
    Components-->>Editor: Validated definition
    Editor->>Components: collapsed(graph, nodes, definition, instance ID)
    Components-->>Editor: Graph containing embedded instance
    Editor->>Editor: Commit one graph edit and add definition to library
    User->>Editor: Run
    Editor->>Runner: Execute graph
    Runner->>Components: Validate and flatten instance
    Components-->>Runner: Inner steps, mapped edges and scopes
    Runner-->>Editor: Per-step report and instance summary
```

Connections crossing the chosen boundary must be exposed, and contraction refuses a cycle through the proposed instance. Each inner step can be cached independently. Undoing creation restores the graph while retaining the definition in the library. Expansion applies the instance's control values and remaps external wires. If a wire cannot be mapped, the editor refuses the edit before replacing the graph. [Component transformations](../src/flow/component.cpp) · [Host contracts](integration.md)

## 6. Interfaces and integration contracts

| Interface | Contract and boundary |
| --- | --- |
| [stepRegistry.h](../include/smartflow/stepRegistry.h) | Step registrations and invocation contracts. |
| [graphData.h](../include/smartflow/graphData.h), [validation.h](../include/smartflow/validation.h), [workspaceData.h](../include/smartflow/workspaceData.h), [project.h](../include/smartflow/project.h), [component.h](../include/smartflow/component.h) | Graph validation, version-1 models, and operations on their JSON values. |
| [runner.h](../include/smartflow/runner.h) | `execute`, execution settings, cache, and observer type. Observers run on the calling thread. |
| [flow.h](../include/smartflow/flow.h) | Convenience include for every headless Flow header. |
| [workflowWorkspaceWidget.h](../include/smartflow/workflowWorkspaceWidget.h) | Qt widget, project and graph operations, execution controls, state snapshots and UI-thread signals. The editor owns supplied Viewer and Results widgets through Qt parenting. |
| [pythonOperation.h](../include/smartflow/pythonOperation.h) | Binds a trusted interpreter, worker, module file and function to a native operation. |
| [Python SDK](../python/smartflow/__init__.py) | `Registry.register`, synchronous `Registry.run`, `Progress`, and `instance`. Registered functions must be importable, named module-level functions. |
| [CLI](../src/app/runner/main.cpp) | Reads one JSON request from stdin and executes a graph or selected project graph. Run reports go to stdout. Request-level errors go to stderr with exit status 2. |

Contract and algorithm IDs and versions in graph data select host-registered implementations. Graphs do not choose arbitrary executable module paths. This does not make registered code untrusted-safe: registered native and Python code executes with the host's available OS permissions. Callbacks and invocation data must not be used after the operation returns; reentrant callbacks need to tolerate parallel execution. See [integration contracts](integration.md).

The documented Windows build uses MSVC 2022 x64, CMake 3.23+, Qt 6.5+ and CPython 3.9+. Installation includes the runtime, Python worker and SDK, examples, headers, libraries and CMake package. ABI and Qt kit compatibility matter to an external C++ host. The default SDK runner path is relative to the installed Python module; an explicit runner can be supplied. [README](../README.md), [CMakeLists.txt](../CMakeLists.txt), [Integration guide](integration.md)

## 7. Quality attributes and constraints

| Attribute | Implemented approach and trade-off |
| --- | --- |
| Compatibility | Version-1 fixtures, retained unknown keys and registrations, and embedded component definitions support round trips and independent instances. Unknown registrations block execution rather than being silently substituted. |
| Responsiveness | The editor uses a background coordinator and queued UI updates. Cancellation and shutdown latency for native work depend on the operation checking cancellation. |
| Concurrency | Parallel ready steps share a budget and respect reentrancy and exclusive resources. Default sequential execution is simpler; parallel callbacks and operations must honor their contracts. |
| Reliability | Structural checks precede replacement, graph edits have undo, and recovery uses atomic writes and stale-writer protection. These mechanisms do not establish crash-free behavior under every OS or filesystem failure. |
| Extensibility | Hosts register contracts and implementations and may provide widgets; JSON projects retain unavailable registrations. A host must still provide compatible registrations to execute. |
| Portability | The source uses Qt and CMake, but the documented packaging path and verified deployment are Windows-specific. Other operating systems and clean-machine installations are not established by the cited checks. |
| Security boundary | Imported graphs refer to registrations, while trusted host configuration supplies Python module paths. Process separation and JSON transport do not constitute an operating-system security sandbox. |

These are source-supported design properties and limitations, not independent performance, security, or availability guarantees. [VERIFICATION](verification.md), [PROVENANCE](provenance.md)

## 8. Verification and limitations

| Behavior | Evidence to inspect |
| --- | --- |
| Graph validation, fixture compatibility, components, scheduling, cache, failure and cancellation | [tests/core.cpp](../tests/core.cpp); coverage summary in [VERIFICATION](verification.md). |
| Editor interactions, undo, recovery, run updates and Use mode | [tests/workspace.cpp](../tests/workspace.cpp), which CMake runs with Qt's offscreen platform. |
| Python registration, transport, errors, parallel workers and installed host | [tests/test_python_host.py](../tests/test_python_host.py), [tests/slow_step.py](../tests/slow_step.py). |
| Installed native desktop journey | [tests/desktop.py](../tests/desktop.py) and the historical Windows observations in [VERIFICATION](verification.md). |
| External host and packaging | [examples/qt-host](../examples/qt-host/main.cpp), [examples/python_host.py](../examples/python_host.py), and the install checks in [Host integration](integration.md). |
| Source include direction and public exports | [Boundary checker](../tools/check_boundaries.py) and the separate installed SDK consumer checks in the [follow-up record](agents/workspace-follow-up.md). |

The December 16 Windows Release record covers five CTest suites, 162 baseline report comparisons, both installed Python environments, eleven installed C++ headers, relocated Qt and Flow-only consumers, and native editor journeys. It also records editor and Flow stress measurements. [Windows verification](verification.md#workspace-refactor-follow-up-2026-12-16) · [Workspace follow-up](agents/workspace-follow-up.md)

## 9. Architecture navigation guide

| Subsystem | Starting points |
| --- | --- |
| Build, targets and installation | [CMakeLists.txt](../CMakeLists.txt), [SmartFlowConfig.cmake.in](../cmake/SmartFlowConfig.cmake.in), [README](../README.md) |
| Public model and execution API | [Installed header map](integration.md#embed-the-editor-in-a-qt-application) |
| Graph, workspace and project data | [graphView.cpp](../src/flow/graphView.cpp), [workspaceData.cpp](../src/flow/persistence/workspaceData.cpp), [project.cpp](../src/flow/persistence/project.cpp) |
| Components | [component.cpp](../src/flow/component.cpp), [component example](../examples/component.project.json) |
| Validation and plans | [validation.cpp](../src/flow/validation.cpp), [executionPlan.cpp](../src/flow/execution/executionPlan.cpp), [runner.cpp](../src/flow/execution/runner.cpp) |
| Run state, scheduling and reports | [runSession.cpp](../src/flow/execution/runSession.cpp), [runScheduler.cpp](../src/flow/execution/runScheduler.cpp), [runWorkers.cpp](../src/flow/execution/runWorkers.cpp), [runPreviews.cpp](../src/flow/execution/runPreviews.cpp), [runnerReport.cpp](../src/flow/execution/runnerReport.cpp) |
| Editor façade, retained edits and run lifecycle | [workflowWorkspaceWidget.cpp](../src/workspace/ui/workflowWorkspaceWidget.cpp), [workspaceEditing.cpp](../src/workspace/workspaceEditing.cpp), [workspaceExecution.cpp](../src/workspace/workspaceExecution.cpp) |
| Editor component commands, file handling and recovery | [workspaceComponentCommands.cpp](../src/workspace/workspaceComponentCommands.cpp), [workspaceFiles.cpp](../src/workspace/workspaceFiles.cpp), [workspaceRecovery.cpp](../src/workspace/workspaceRecovery.cpp) |
| Canvas, shell and panels | [canvasWidget.cpp](../src/workspace/ui/canvasWidget.cpp), [workspaceLayout.cpp](../src/workspace/ui/workspaceLayout.cpp), [workspaceDock.cpp](../src/workspace/ui/workspaceDock.cpp), [workspaceRunSettings.cpp](../src/workspace/ui/workspaceRunSettings.cpp) |
| Component menus and Use mode | [workspaceComponents.cpp](../src/workspace/ui/workspaceComponents.cpp), [workspaceUse.cpp](../src/workspace/ui/workspaceUse.cpp) |
| Inspector | [inspection.cpp](../src/workspace/ui/inspection.cpp) |
| Gantt timeline | [gantt.cpp](../src/workspace/ui/gantt.cpp) and [report timing](../src/flow/execution/runnerReport.cpp) |
| Image demo registry and standalone Viewer | [imageDemo.cpp](../src/app/demo/imageDemo.cpp), [imageViewerWidget.cpp](../src/app/desktop/imageViewerWidget.cpp), [imagePreviewWidget.cpp](../src/app/desktop/imagePreviewWidget.cpp), [image-contours.graph.json](../examples/image-contours.graph.json) |
| Python registration, execution and packaging | [runtime.cpp](../src/runtime/runtime.cpp), [pythonOperation.cpp](../src/flow/pythonOperation.cpp), [worker.py](../python/smartflow/worker.py), [SDK](../python/smartflow/__init__.py), [CLI request](../src/app/runner/runnerRequest.cpp), [package_python.py](../cmake/package_python.py) |
| Demo and integration | [src/app/desktop/main.cpp](../src/app/desktop/main.cpp), [src/app/demo/demo.cpp](../src/app/demo/demo.cpp), [host integration](integration.md) |
| Tests and history | [tests](../tests), [VERIFICATION](verification.md), [PROVENANCE](provenance.md) |

Start with the README and the numeric graph example, then use the integration guide to find the public contracts. Follow `validate` and `execute` to trace a run. [README](../README.md), [number.graph.json](../examples/number.graph.json), [flow.h](../include/smartflow/flow.h), [INTEGRATION](integration.md), [validation.cpp](../src/flow/validation.cpp), [runner.cpp](../src/flow/execution/runner.cpp)

### Open questions

- The repository documents no verified clean-machine installation or non-Windows deployment; behavior in those environments remains to be established.
- The repository does not specify a formal security isolation guarantee for host-provided operations. The architecture should not be used as evidence of one.
- The recorded stress runs cover synthetic bursts and one local Windows kit. Performance ceilings for larger graphs, more sustained preview traffic and long-running host operations remain open. [Stress measurements](agents/workspace-follow-up.md#measurements-and-decisions)
