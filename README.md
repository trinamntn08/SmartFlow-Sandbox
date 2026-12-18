# SmartFlow Sandbox

A native Qt pipeline workspace widget that can run on its own or inside a host application. The included workflow sends **7** from a C++ source into a Python multiply step. Press **Run pipeline** to see **21** in the Viewer. Select the scale step to edit its factor or switch its implementation to C++ with the same wiring.

![Installed native workspace widget with the scale result and execution timings](docs/images/native-edited.png)

## Build and launch on Windows

Use x64 MSVC 2022, CMake 3.23 or newer, a matching Qt 6.5+ MSVC kit with Widgets, Concurrent and Test, and a standard Windows x64 CPython 3.9+ installation. The tested kit was Qt 6.11.1. The source checkout includes the entire application, its examples, and its test fixtures.

```powershell
$qtKit = 'C:/Qt/6.11.1/msvc2022_64'
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 "-DCMAKE_PREFIX_PATH=$qtKit"
cmake --build build --config Release --parallel 8
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix "$PWD/out"
& .\out\bin\smartflow-sandbox.exe
```

Pass `-DPython3_EXECUTABLE=C:/path/to/python.exe` during configuration to select the interpreter to distribute. Installation stages Qt's runtime and Windows platform plugin, the MSVC runtime, a private CPython interpreter and standard library, the SDK, and the examples. Copy the complete install folder to relocate the application. No network service is involved in editing or running the demo.

The selected interpreter precompiles its standard library during packaging. The ZIP retains the Python sources for inspection. Rebuild the runtime to change that library, since the archive contains matching bytecode. The SDK and registered operations remain separate from this archive. See the [worker measurements](docs/roadmap.md#python-worker-decision).

Reconfiguring a build with another interpreter rebuilds the private runtime as a complete stage. Install into a fresh prefix when changing Python versions so the deployment contains only the selected runtime.

## Build and debug in VS Code

Install the recommended **CMake Tools** and **C/C++** extensions. Set `QTDIR` to the Qt MSVC x64 kit before starting VS Code, for example:

```powershell
$env:QTDIR = 'C:/Qt/6.11.1/msvc2022_64'
code .
```

In CMake Tools, select configure preset **Windows x64 MSVC (QTDIR)**. Select the **Release**, **RelWithDebInfo**, or **Debug** build preset; corresponding test presets use the same names. All three share `build-vscode`, a Visual Studio multi-configuration build tree. Select `smartflow-sandbox` as the launch target and use **SmartFlow (CMake target)** in Run and Debug. It supplies the Qt runtime path from the configured kit.

For a machine-specific Qt path without setting an environment variable for every VS Code session, copy `cmake/CMakeUserPresets.example.json` to `CMakeUserPresets.json`, edit its `QTDIR` to match your kit, and select **Windows x64 MSVC (local Qt)** and one of its matching build/test presets. The user preset is ignored by Git. The project still supports the command-line build above.

To open a graph, workspace or project ([numbers](examples/number.project.json), [with a component](examples/component.project.json)) directly:

```powershell
& .\out\bin\smartflow-sandbox.exe .\examples\number.workspace.json
```

The optional `file` argument opens a graph, workspace, or project. Add `--use` to open the active graph in Use mode. The app saves recovery data in the local application data folder. For an isolated test run, set `SMARTFLOW_TEST_DATA_DIR` to a separate directory before launching.

Workflows require graph schema version 2. A node stores its registered step type as `stepType`. Files and recovery data from builds that used graph schema version 1 are incompatible.

## Try image contour detection

Open **Graph → Workflows → Image contours** and choose **Run pipeline**. Select **Detect contours** to see the outlines of the sample's three shapes.

- Select a node to see its first output in Viewer. Right-click a node and choose **View port** to inspect another output or a connected input. On **Detect contours**, choose **Outputs → objects** to see the count.
- Select **Blur** on the canvas to change the radius. Select **Threshold** to choose how bright a pixel must be to enter the mask or enable **Dark foreground**. Select **Detect contours** to adjust the smallest object to outline. Run again to see the effect.
- Choose **Open image…** in the Viewer to run on your own image, or **Use sample** to restore the shapes. The selected file is used for the current workspace widget session. Large images are scaled to fit 1024 × 1024 pixels, with file and decode limits of 32 MB and 24 megapixels.

The image steps also appear in **Add node**. You can open the demo graph directly. [Image contours graph](examples/image-contours.graph.json)

```powershell
& .\out\bin\smartflow-sandbox.exe .\examples\image-contours.graph.json
```

## Edit a workflow

- Add a registered step from the chooser, or right-click empty canvas to place it at the pointer. Drag nodes to move them. Drag the background or use arrow keys to pan. Wheel to zoom about the pointer, use the buttons to zoom about the center, or choose **Fit graph**.
- Drag an output to an input, click the output then the input, or choose a source in the inspector. Drag from a connected input to another compatible input to rewire it. Drop it on empty canvas to disconnect it, or press **Escape** during the drag to cancel. You can also choose **Disconnected** in the inspector. Undo restores the wire. The workspace widget checks port types and cycles when wiring.
- Select a node to edit its algorithm and parameters. **Delete** removes the selected node and its edges. Undo and redo retain node IDs, wiring, and positions. The workspace widget keeps at least one node. The canvas also supports keyboard focus traversal and activation of headers and ports.
- Viewer follows the selected node and shows its first output from the current run. Right-click a node and choose **View port** to see another output or the value coming into an input.
- Use each panel's selector to swap displays or add a closed display alongside the others. Drag a divider or focus it and use the arrow keys.
- **File** opens a project, workspace or graph, saves the project, exports the active graph as version-1 workspace JSON, and exports transient run diagnostics. Opening a graph or workspace replaces the active graph as one undoable edit. Opening a project loads all of its graphs and starts a fresh undo history. **Graph** shows the active graph and lets you switch, add or remove graphs. **Graph → Workflows** selects a preset or imports and exports reusable graph JSON. The app keeps named workflows and recovery data in separate files in the local application data folder.
- **Graph → Components** packages chosen steps as one reusable node. **Create component…** asks for a title, the steps to include, and which inputs, outputs and parameters to expose. Expose every connection to the rest of the graph. The workspace widget refuses a selection that would create a cycle through the new instance. Undo restores the steps and keeps the reusable definition in the library. **Insert** adds a library component as one node or as separate steps. **Expand selected component** restores its steps when their connections can be mapped. **Update selected from library** takes a higher version when its wired ports still fit. **Edit a copy of selected…** opens its steps as a new graph. Import and export components as individual JSON files. Each instance embeds its own definition and can run independently of the library. The inspector edits exposed controls, and the Gantt shows the instance's inner steps. Components are one level deep.
- Open **Run settings** to choose **Sequential** or **Parallel**, set the number of **Threads** available in Parallel mode, or enable **Live updates** to rerun shortly after a graph or input change. While a pipeline runs, the header offers **Cancel pipeline**, which stops the current run and clears queued requests. The next edit can schedule a new Live run. A failed step skips its consumers while independent branches finish.
- The Gantt shows ready-queue and execution spans, with a percentage for steps that report progress. Select a row to inspect that step. Run again to see cache reuse. The Viewer clears the prior report after a graph or input change, when opening a replacement, and when starting a new run. Removing an inactive graph keeps the active run visible. Python failures appear on the step with traceback text or the worker's exit status and code.

Choose **Use** in the Build/Use selector to work with a component's exposed controls and outputs. Select a **Tool**, edit its controls, choose an **Output**, and run the pipeline; the whole active graph runs, including steps supplying the component. Undo and redo apply to control edits. Use mode keeps Viewer visible when the layout includes it. Its mode, tool and output choices are saved separately for each graph. Return to **Build** to change the graph or its components. A graph without a component displays guidance for creating one. Open the component example directly in Use mode:

```powershell
& .\out\bin\smartflow-sandbox.exe --use .\examples\component.project.json
```

## Embed the workspace widget or run a Python graph

C++ hosts can embed `smartflow::WorkflowWorkspaceWidget` or link `SmartFlow::Flow` directly with Qt Core alone. Python hosts register module-level functions and execute version-2 graphs through the same C++ engine. The integration guide covers the installed package, widget ownership, reusable execution plans, callback rules and interpreter behavior. [Host integration](docs/integration.md)

Start with the [system architecture PDF](docs/SmartFlow-Sandbox-System-Architecture.pdf) for a one-page overview, a workflow walkthrough, and a short reading path. The [beginner architecture guide](docs/architecture-for-beginners.html) follows the Number scale demo from the Run button to the Viewer and links to reading guides for each subsystem. The [architecture diagram](docs/architecture-diagram.html) shows the app, shared engine and host integrations. The [system architecture](docs/architecture.html) covers the design and implementation flows. [Reference comparison and verification](docs/verification.md) records screenshots, compatibility, test commands and differences. [Source provenance](docs/provenance.md) records both reference revisions.

The December 13 closeout records the measured decisions to keep synchronous recovery and fresh Python workers with JSON pipes. The December 16 follow-up adds the workspace widget lifetime, identity, undo and run changes, the workspace build boundary and the latest Windows verification. [December 13 closeout](docs/roadmap.md#final-architecture-review) · [Workspace follow-up](docs/agents/workspace-follow-up.md) · [Latest verification](docs/verification.md#workspace-refactor-follow-up-2026-12-16)

The [source map](docs/architecture.html#9-architecture-navigation-guide) starts in `src/flow/` for the domain model, with `execution/` for plans and runs and `persistence/` for documents. `src/workspace/` coordinates workspace widget state and `src/workspace/ui/` holds the canvas and panels. The desktop and CLI under `src/app/` use `src/runtime/` for Python registration and paths. Public headers for embedding are in `include/smartflow/`.

## C++ formatting

See the [C++ coding style](docs/coding-style.md) for naming, header layout and declaration conventions.

The repository's `.clang-format` defines the C++ style, including braces on their own lines and blank lines between definitions. The Visual Studio 2022 LLVM tools include clang-format; use that executable or another clang-format 16 installation. From PowerShell, check or format all tracked C++ files:

```powershell
$clangFormat = 'C:/Program Files/Microsoft Visual Studio/2022/Community/VC/Tools/Llvm/x64/bin/clang-format.exe'
git ls-files '*.cpp' '*.h' | ForEach-Object { & $clangFormat --dry-run --Werror $_; if ($LASTEXITCODE -ne 0) { throw "Formatting needed: $_" } }
git ls-files '*.cpp' '*.h' | ForEach-Object { & $clangFormat -i $_; if ($LASTEXITCODE -ne 0) { throw "Formatting failed: $_" } }
```

Adjust the path for another Visual Studio edition or a clang-format on `PATH`. Run `python tools/check_cpp_headers.py` to check C++ filenames, matching source headers, first includes, and include-only stubs. The Release CTest suite also runs the include and SDK export boundary check with the configured Qt kit.

## Coding agents

In the source checkout, [AGENTS.md](AGENTS.md) shares repository guidance across Codex/GPT, Gemini and Claude Code. The SmartSmash roles and delivery/review skills are adapted to this native Qt/C++ and Python project. Setup: [Codex](docs/codex-setup.md), [Gemini/Antigravity](docs/gemini-setup.md), [Claude Code](docs/claude-setup.md). Use the [shared workflow](docs/agents/workflow.md) and run `python tools/check_agents.py` (Python 3.11+) when updating the agent setup. Agent configuration, skills and checker are development files and are not included in the application install.
