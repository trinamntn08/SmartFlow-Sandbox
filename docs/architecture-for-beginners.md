# Learn the SmartFlow Sandbox architecture

In SmartFlow Sandbox you can connect steps, change their settings, run the workflow, and inspect what each step produced. Start with **Number scale**, a workflow that sends `7` into a multiply step and shows `21` in the Viewer. The same editor can live inside another Qt app, and the same workflow engine can run without opening a window.

## Read the two boxes on the canvas

Open [number.graph.json](../examples/number.graph.json). The `nodes` list describes the two boxes and the `edges` list describes the line between them.

- A **node** is a step placed in a workflow. Here the nodes have IDs `source` and `scale`.
- A **port** is a named place where a step receives or produces a value. Both steps use a port named `number`. The **wire** connects `source.number` to `scale.number` so the value `7` becomes the scale step's input.
- A **contract** describes the shape of the step, including its input and output ports and the kinds of values they carry. `number.scale` receives a number and produces a number.
- An **algorithm** is a registered way to do that step's work. The graph picks `multiply-python` and sets `factor` to `3`. You can switch the algorithm to `multiply-native` in the inspector and keep the wire because the contract still describes the same ports.
- A **reusable component** is a small workflow you can place as one node with selected ports and settings exposed. The [component example](../examples/component.project.json) shows **Scale twice** as one box while the engine runs two multiply steps inside it.

## Who does what?

```mermaid
flowchart LR
    Desktop[Qt desktop app] -->|Registry, examples and Viewer| Editor[Workflow editor]
    Editor -->|Graph, registered operations and run settings| Flow[C++ Flow engine]
    Flow -->|Progress and results| Editor
    Flow -->|JSON inputs, settings and context| Python[Python worker process]
    Python -->|JSON events and return value| Flow
    Editor -->|Saved project and recovery data| Files[Local JSON files]
    Files -->|Graph, workspace or project data| Editor
```

The desktop app assembles the window, the demo steps and the Viewer. The editor keeps track of what you are editing and asks Flow to run the graph. Flow decides which steps are ready and sends the Python step's data to a separate process. The editor shows the run reports and can save the project locally. The [runner](../src/app/runner/README.md) and [C++ hosts](../include/smartflow/README.md) can also call Flow directly.

## Follow Run pipeline from 7 to 21

After [building and installing](../README.md#build-and-launch-on-windows), run this from the checkout. The temporary data directory gives the walkthrough its own recovery file.

```powershell
$env:SMARTFLOW_TEST_DATA_DIR = Join-Path ([System.IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString())
& .\out\bin\smartflow-sandbox.exe .\examples\number.graph.json
Remove-Item Env:SMARTFLOW_TEST_DATA_DIR
```

Click **Run pipeline**. The Viewer shows **21**. This diagram follows a fresh run, when Flow needs to execute both steps.

```mermaid
sequenceDiagram
    actor User
    participant Editor as Qt workspace editor
    participant Flow as C++ Flow engine
    participant Worker as Python worker
    participant Viewer
    User->>Editor: Click Run pipeline
    Editor->>Flow: Prepare and run the current graph in the background
    Note over Flow: Validate the graph and run the C++ source to get 7
    Flow->>Worker: Run scale with input 7 and factor 3
    Worker-->>Flow: Return 21 as JSON
    Flow-->>Editor: Report the settled result for scale
    Editor-->>Viewer: Notify it that the run report changed
    Note over Viewer: Read the scale output and display 21
```

1. **The button starts a run.** The **Run pipeline** handler calls the widget's `start()` method. The workspace checks the active graph, then sends a snapshot of the graph and registry to a background job so the window stays responsive. [Button handler](../src/workspace/ui/workspaceLayout.cpp#L337) · [`WorkflowWorkspaceWidget::start()`](../src/workspace/ui/workflowWorkspaceWidget.cpp#L127) · [`WorkspaceExecution::begin()`](../src/workspace/workspaceExecution.cpp#L164)
2. **Flow prepares the order of work.** The plan checks the nodes against registered contracts and algorithms, checks that required inputs are connected and port types agree, and rejects cycles. It records that `scale` needs `source` to finish first. [Plan construction](../src/flow/execution/executionPlan.cpp#L7) · [`validateGraph()`](../src/flow/validation.cpp#L232)
3. **The source provides `7`.** The `constant` C++ operation returns the node's `value` setting. The run reads that settled output through the wire and supplies it to `scale` under the input name `number`. [`addNumberSteps()`](../src/app/demo/demo.cpp#L32) · [`RunSession::run()`](../src/flow/execution/runSession.cpp#L83)
4. **Python multiplies by `3`.** The C++ adapter starts the worker and sends JSON containing `inputs`, `params`, and `context`. The worker loads the registered `scale()` function, calls it, and sends back `{"value": 21}`. Flow checks the number and records it as a settled output. [`pythonOperation()`](../src/flow/pythonOperation.cpp#L8) · [Worker `main()`](../python/smartflow/worker.py#L62) · [`scale()`](../examples/scale.py#L1) · [`RunSession::finish()`](../src/flow/execution/runSession.cpp#L21)
5. **Qt updates the Viewer.** The workspace publishes progress and completion reports on the UI thread. The standalone Viewer listens to those signals and refreshes from the latest report. For this graph, it reads `lastRun()["outputs"]["scale"]` and shows `21`. [Report delivery](../src/workspace/workspaceExecution.cpp#L221) · [Viewer signal connections](../src/app/desktop/imageViewerWidget.cpp#L141) · [`refreshRun()`](../src/app/desktop/imageViewerWidget.cpp#L218)

## Read the code in this order

Start at the **Run pipeline** handler. Follow the first three guides down to the engine, then open the Python guide when you reach the worker. Use the other guides when you want to explore beyond this run.

| Order | Guide | What to look for |
| --- | --- | --- |
| 1 | [Workspace UI](../src/workspace/ui/README.md) | Canvas, inspector, and the Run button |
| 2 | [Workspace state](../src/workspace/README.md) | Editing, undo, and starting work in the background |
| 3 | [Flow execution](../src/flow/execution/README.md) | Plan, step order, cache, and run reports |
| 4 | [Python SDK and worker](../python/smartflow/README.md) | What crosses the process boundary |
| 5 | [Flow model](../src/flow/README.md) | Port rules, registered operations, and reusable components |
| 6 | [Saved documents](../src/flow/persistence/README.md) | Graphs, workspaces, projects, and recovery |
| 7 | [Desktop startup](../src/app/desktop/README.md) | Opening a file and attaching the Viewer |
| 8 | [Demo setup](../src/app/demo/README.md) | Where the sample graphs and operations come from |
| 9 | [Runtime paths](../src/runtime/README.md) | How the app finds the interpreter and worker |
| 10 | [Command-line runner](../src/app/runner/README.md) | Running the same graph without an editor |
| 11 | [Public C++ headers](../include/smartflow/README.md) | Using the widget or engine from another app |

- **I want to change a node control.** Start with the [inspector](../src/workspace/ui/README.md) for what the user sees, then read the [workspace guide](../src/workspace/README.md) for how the edit is applied and undone.
- **I got a wrong result.** Inspect the node's inputs and settings, then check how [Flow execution](../src/flow/execution/README.md) gets those inputs and settles the output. If only the Viewer looks wrong, follow [its report lookup](../src/app/desktop/README.md).
- **I want to understand what gets saved.** Compare the three number files in the [saved documents guide](../src/flow/persistence/README.md). It shows where the factor, canvas position, and layout end up.

For detailed contracts and runtime behavior, see the [system architecture](architecture.md) and [host integration guide](integration.md).
