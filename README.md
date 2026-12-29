# SmartFlow Sandbox

SmartFlow Sandbox is a desktop app for Windows and Linux that builds data pipelines by connecting steps on a canvas. Each step can run C++ or Python. You see the result of every step and how long it took. The workspace also works as a Qt widget inside your own application.

For a browser or another host that runs its own operations, use the [portable C++ coordinator](#build-the-webassembly-coordinator). The native SDK and WebAssembly module share scheduling code. The host keeps its data and workers.

### Interactive guide

Open `docs/guide/index.html` in a browser from a checkout or an install. Click a button, menu or panel in the app screenshot to see how it works, or start with the guided tour.

[![SmartFlow window with numbers on its main parts](docs/images/ui-overview.png)](docs/guide/index.html)

## The app at a glance

Click a line to read more. The numbers match the picture.

<details><summary><b>1. File</b>: open and save your work</summary>

**Open…** loads a project, a workspace or a single graph. **Save project…** keeps all your graphs and components in one file. You can also export the active graph with its layout, or a report of the last run.

[See the File menu in the guide](docs/guide/index.html#build/file)

</details>

<details><summary><b>2. Graph</b>: switch graphs, load examples, make components</summary>

A project can hold several graphs. **Workflows** has two ready-made examples. **Components** packs several steps into one reusable node.

[See the Graph menu in the guide](docs/guide/index.html#build/graph-menu)

</details>

<details><summary><b>3. Build / Use</b>: edit the graph, or use it as a tool</summary>

**Build** shows the full editor. **Use** hides the graph and shows one component as a simple form, with its controls and its result.

[See Use mode in the guide](docs/guide/index.html#use/use-panel)

</details>

<details><summary><b>4. Run pipeline</b>: run every step in the right order</summary>

During a run the button becomes **Cancel pipeline**. If it is greyed out, a message above the panels says what to fix. If a step fails, the steps that need its result are skipped and the other branches still finish.

[See Run pipeline in the guide](docs/guide/index.html#build/run)

</details>

<details><summary><b>5. Run settings</b>: one step at a time, in parallel, or live</summary>

**Execution** chooses Sequential or Parallel. **Threads** sets how many threads the steps share in Parallel mode. **Live updates** runs the pipeline again after each change.

[See Run settings in the guide](docs/guide/index.html#build/run-settings)

</details>

<details><summary><b>6. Add steps</b>: choose a step, add it, undo it</summary>

Pick a step in the list and press **Add node**, or right-click an empty place on the canvas. **Undo** and **Redo** cover steps, wires, settings and node positions (**Ctrl+Z**, **Ctrl+Y**).

[See Choose a step in the guide](docs/guide/index.html#build/step-chooser)

</details>

<details><summary><b>7. Node</b>: one step of the pipeline</summary>

Inputs are on the left and outputs on the right. Click a node to see its settings and its result. Drag it to move it. Right-click it to choose which value Viewer shows. After a run, the line at the bottom is green when the step worked, red when it failed and grey when it was skipped or cancelled.

[See a node in the guide](docs/guide/index.html#build/node)

</details>

<details><summary><b>8. Wire</b>: carries a result to the next step</summary>

Drag from an output dot to an input dot to connect two steps. Drag from a connected input to an empty place to disconnect it. The app refuses loops and types that do not match.

[See a wire in the guide](docs/guide/index.html#build/wire)

</details>

<details><summary><b>9. Step inspector</b>: settings of the selected step</summary>

Change the method, the parameters and the inputs here. After typing a value, press **Enter** and run again. If a step fails, its error message is here too.

[See Step inspector in the guide](docs/guide/index.html#build/inspector)

</details>

<details><summary><b>10. Execution Gantt</b>: when each step ran, and for how long</summary>

The dotted part of a bar is time spent waiting. The solid part is time spent working. Click a row to select that step.

[See Execution Gantt in the guide](docs/guide/index.html#build/gantt)

</details>

<details><summary><b>11. Viewer</b>: the result of the selected step</summary>

Shows a number, a text or a picture. Right-click a node and choose **View port** to see another output, or a value that comes into the step.

[See Viewer in the guide](docs/guide/index.html#build/viewer)

</details>

The name at the top of each panel is a list. Use it to swap panels or to bring back one you closed. Drag the lines between panels to resize them.

## Inspect a run in the Log

Press **Log** in the toolbar in Build or Use mode. The workspace records events even while the panel is closed. Run **Number scale** twice and filter by the second run to see which steps reused cached results.

- Search the messages or filter by level, category, run or the selected node. In Build mode, press **Enter** on a step row to select its node in the graph and Gantt. A component step selects its instance.
- Use **Details** to read the diagnostic text, including Python tracebacks when available. **Pause** holds back new rows while execution continues. **Follow** keeps the newest visible row in view.
- **Copy** takes the selected entry. **Export** writes the filtered rows as UTF-8 text. Check the text for private paths or exception messages before sharing. The File menu's **Export run diagnostics** still saves the full last-run report.
- **Clear** empties the Log and leaves the graph and run report intact. Each workspace keeps up to 2,000 entries in memory. Loading another document, switching graphs or closing the workspace discards that history.

The desktop app saves a JSON Lines file for each session in `logs` beside the recovery data (`%LOCALAPPDATA%\SmartFlow\SmartFlow Sandbox\logs` on Windows). A sudden exit leaves the last messages in a separate `.tail` file. A normal exit removes that file. The app removes old sessions automatically.

Logs mask common password and token formats and the home directory. Check files before sharing them. Optional crash dumps can contain unfiltered memory. All files stay local. [Log files and crash reports](docs/architecture.md#log-files-and-crash-reports) · [Reuse the module](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/src/applog/README.md)

[Explore the Log in the interactive guide](docs/guide/index.html#log/log-panel)

## Your first run

1. Build and start the app on [Windows](#build-and-launch-on-windows) or [Linux](#build-and-launch-on-linux). It opens with two steps: **Number source** sends 7 to **Scale number**, which multiplies it by 3.
2. Press **Run pipeline**. **Viewer** shows **21**.
3. Select **Scale number**, type 5 in **Factor** and press **Enter**. Run again to get **35**.
4. Change **Method** to **Multiply · C++** and run again. The result is the same, and the Gantt shows that it is much faster.

## Try image contour detection

![Image contours graph with three outlined shapes in Viewer](docs/guide/images/image.png)

1. Open **Graph → Workflows → Image contours** and press **Run pipeline**.
2. Select **Detect contours** to see the outlines of the three shapes. To see how many there are, right-click the node and choose **View port → Outputs → objects**.
3. Select **Blur**, **Threshold** or **Detect contours**, change a setting and run again to see the effect.
4. Choose **Open image…** in Viewer to use your own picture, and **Use sample** to go back.

Images are scaled to fit 1024 × 1024 pixels. The limits are 32 MB and 24 megapixels. You can also open the [example graph](examples/image-contours.graph.json) directly:

```powershell
& .\out\bin\smartflow-sandbox.exe .\examples\image-contours.graph.json
```

## Build and launch on Windows

Use x64 MSVC from Visual Studio 2022 or later, CMake 3.23 or newer (the one in Visual Studio works), a matching Qt 6.5+ MSVC kit with Widgets, Concurrent and Test, and a standard Windows x64 CPython 3.9+ installation. The tested kit was Qt 6.11.1. The source checkout includes the entire application, its examples, and its test fixtures.

This command finds Visual Studio, CMake, Qt and Python on your PC, then configures, builds, tests, installs into `out` and starts the app:

```powershell
powershell -ExecutionPolicy Bypass -File .\tools\build.ps1 -Run
```

The script selects an installed Visual Studio and Qt kit and a compatible CMake. Add `-QtKit D:/Qt/6.8.3/msvc2022_64` if Qt is in an unusual place, `-Python C:/path/to/python.exe` to choose the interpreter, or `-SkipTests` for a quicker build. Each Visual Studio and Qt combination has its own build folder, such as `build-vs18-qt6.8.3`.

To run the steps yourself, set your Qt folder and Visual Studio version in these commands:

```powershell
$qtKit = 'C:/Qt/6.11.1/msvc2022_64'
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 "-DCMAKE_PREFIX_PATH=$qtKit"
cmake --build build --config Release --parallel 8
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix "$PWD/out"
& .\out\bin\smartflow-sandbox.exe
```

Windows CTest runs use separate hidden desktops, so test windows and input stay off your active desktop. The launcher waits for each test and passes its output and result back to CTest. The [verification guide](docs/verification.md#reproduce-the-checks) shows how to run the installed desktop smoke test the same way.

Pass `-DPython3_EXECUTABLE=C:/path/to/python.exe` during configuration to select the interpreter to distribute. Installation stages Qt's runtime and Windows platform plugin, the MSVC runtime, a private CPython interpreter and standard library, the SDK, and the examples. Copy the complete install folder to relocate the application. No network service is involved in editing or running the demo.

Crash dumps are off by default. To enable them, add `-DSMARTFLOW_CRASH_REPORTS=ON` to the configure command. CMake downloads a pinned release of sentry-native, verifies the archive hash and installs the crash handler beside the app. Keep the matching `smartflow-sandbox.pdb` from the build folder to read dumps. [Build details](docs/architecture.md#b2-build-targets-and-the-sdk-layout)

The selected interpreter precompiles its standard library during packaging. The ZIP retains the Python sources for inspection. Rebuild the runtime to change that library, since the archive contains matching bytecode. The SDK and registered operations remain separate from this archive. See the [worker measurements](docs/roadmap.md#python-worker-decision).

Reconfiguring a build with another interpreter rebuilds the private runtime as a complete stage. Install into a fresh prefix when changing Python versions so the deployment contains only the selected runtime.

## Build and launch on Linux

Use a C++17 compiler, CMake 3.23+, Ninja, Qt 6.5+ with Core, Gui, Widgets, Concurrent and Test, and CPython 3.9+. On Debian 13 x86-64, install the development dependencies with:

```bash
sudo apt-get update
sudo apt-get install g++ cmake ninja-build python3 qt6-base-dev qt6-qpa-plugins
```

From the checkout:

```bash
cmake --preset linux-release
cmake --build --preset linux-release
ctest --preset linux-release
cmake --install build-linux --prefix "$PWD/out"
./out/bin/smartflow-sandbox
```

The Linux install uses system Qt libraries and the `python3` on `PATH`. For an X11 runtime on Debian, install `libqt6widgets6 libqt6concurrent6 qt6-qpa-plugins python3`. Install `qt6-wayland` for the native Wayland plugin. Keep the installation's `bin`, `python`, and `examples` paths under the same prefix. In the build tree, `-DPython3_EXECUTABLE=/path/to/python3` selects the worker interpreter and the Python used by CTest.

Run the app in a desktop session. To try the component example with isolated recovery data:

```bash
SMARTFLOW_TEST_DATA_DIR="$(mktemp -d)" ./out/bin/smartflow-sandbox --use ./out/examples/component.project.json
```

Use the `linux-release` configure, build, and test presets in VS Code CMake Tools.

## Build and debug in VS Code

Install the recommended **CMake Tools** and **C/C++** extensions. Set `QTDIR` to the Qt MSVC x64 kit before starting VS Code, for example:

```powershell
$env:QTDIR = 'C:/Qt/6.11.1/msvc2022_64'
code .
```

In CMake Tools, select configure preset **Windows x64 MSVC (QTDIR)**. Select the **Release**, **RelWithDebInfo**, or **Debug** build preset; corresponding test presets use the same names. All three share `build`, the same Visual Studio build tree as the commands above. Select `smartflow-sandbox` as the launch target and use **SmartFlow (CMake target)** in Run and Debug. It supplies the Qt runtime path from the configured kit.

For a machine-specific Qt path without setting an environment variable for every VS Code session, copy `cmake/CMakeUserPresets.example.json` to `CMakeUserPresets.json`, edit its `QTDIR` to match your kit, and select **Windows x64 MSVC (local Qt)** and one of its matching build/test presets. The user preset is ignored by Git. The project still supports the command-line build above.

To open a graph, workspace or project ([numbers](examples/number.project.json), [with a component](examples/component.project.json)) directly:

```powershell
& .\out\bin\smartflow-sandbox.exe .\examples\number.workspace.json
```

The optional `file` argument opens a graph, workspace, or project. Add `--use` to open the active graph in Use mode. The app saves recovery data in the local application data folder. For an isolated test run, set `SMARTFLOW_TEST_DATA_DIR` to a separate directory before launching.

Graphs use schema version 2. Nodes store their registered step type as `stepType` and their method reference as `algorithm`. Projects and recovery save as `projectVersion` 2. Version 1 projects with schema 2 graphs still open. Standalone workspaces and components use their own version 1 formats.

The project library stores one definition per component ID and version, and nodes refer to it. Standalone graph and workspace exports carry their own definitions.

## Files, components and recovery

The [interactive guide](docs/guide/index.html) explains each command. These details matter when you share files or reuse components.

- **Opening files:** a project loads all of its graphs and starts a fresh undo history. A graph or workspace replaces the active graph as one undoable edit.
- **Recovery:** the app keeps named workflows and recovery data in separate files in the local application data folder.
- **Creating components:** expose every connection to the rest of the graph. The app refuses a selection that would create a cycle through the new node. Components are one level deep.
- **Component library:** the project library includes the definitions its graphs use. If an opened graph has a different definition under an existing ID and version, the app gives the incoming component a new ID and says so in the banner.
- **Missing components:** if a node refers to a missing definition, import that component to make the graph runnable.
- **Use mode:** the mode, tool and output choices are saved for each graph. Running in Use mode runs the whole active graph, including the steps that feed the component.

To open the component example directly in Use mode:

```powershell
& .\out\bin\smartflow-sandbox.exe --use .\examples\component.project.json
```

## Embed the workspace widget or run a Python graph

C++ hosts can embed `smartflow::WorkflowWorkspaceWidget` or link `SmartFlow::Flow` directly with Qt Core alone. Python hosts register module-level functions and execute graphs through the same C++ engine. The integration guide covers the installed package, widget ownership, reusable execution plans, callback rules and interpreter behavior. [Host integration](docs/integration.md)

The architecture guide follows Number scale from Run to Viewer, then covers the workspace, Flow engine, documents, and host boundaries in code. [System architecture](docs/architecture.md) · [PDF](docs/SmartFlow-Sandbox-System-Architecture.pdf) · [Verification](docs/verification.md) · [Source provenance](docs/provenance.md)

The December 13 closeout records the measured decisions to keep synchronous recovery and fresh Python workers with JSON pipes. Later changes cover the workspace widget lifetime, undo and run behavior, and single-definition project storage. [December 13 closeout](docs/roadmap.md#final-architecture-review) · [Workspace follow-up](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/docs/agents/archive/workspace-follow-up.md) · [Issue 5 verification](docs/verification.md#issue-5-integration)

## TypeScript SDK

The [TypeScript SDK](sdk/typescript/README.md) packages a runner, graph validation and workspace exchange with the WebAssembly module. Browser and Node hosts supply the step implementations. The [integration guide](docs/integration.md#integer-settings-and-child-processes) covers integer constraints and trusted external workers for native hosts.

## Build the WebAssembly coordinator

From a source checkout, put Zig 0.14.1 on `PATH` and use Python 3 and Node.js (tested with Node 24). This build needs no Qt installation. On Linux use `python3` if needed.

```sh
python tools/build_wasm.py build/smartflow.wasm
node tests/portable.mjs build/smartflow.wasm
```

The build prints the SHA-256 digest. The test doubles three values as they arrive, cancels after the first result on a second run and completes a fresh run. Expect `[[2,4,6],[2],[2,4,6]]` and failure-case states `[3,2,5,2]`. Build the native SDK and the module at the same commit when comparing hosts. See [ABI 1 and host responsibilities](docs/integration.md#external-event-loop-and-webassembly) and [verified results](docs/verification.md#portable-scheduling).

## C++ formatting

See the [C++ coding style](docs/coding-style.md) for naming, header layout and declaration conventions.

The repository's `.clang-format` defines the C++ style, including braces on their own lines and blank lines between definitions. The Visual Studio 2022 LLVM tools include clang-format; use that executable or another clang-format 16 installation. From PowerShell, check or format all tracked C++ files:

```powershell
$clangFormat = 'C:/Program Files/Microsoft Visual Studio/2022/Community/VC/Tools/Llvm/x64/bin/clang-format.exe'
git ls-files '*.cpp' '*.h' | ForEach-Object { & $clangFormat --dry-run --Werror $_; if ($LASTEXITCODE -ne 0) { throw "Formatting needed: $_" } }
git ls-files '*.cpp' '*.h' | ForEach-Object { & $clangFormat -i $_; if ($LASTEXITCODE -ne 0) { throw "Formatting failed: $_" } }
```

To check only the lines changed since the last commit, use the `git-clang-format` script. It needs the `clang-format` from the same LLVM installation, either on `PATH` or given with `--binary`. It prints the corrections and leaves the files alone. Stage new files first, because it skips untracked ones. Apply the corrections to your own lines and leave the rest of the file as it is. Versions format some code differently, so name the version you used when it is not 16.

```powershell
python 'C:/Program Files/LLVM/bin/git-clang-format' --diff
```

On Linux, run `git clang-format --diff`. Adjust the path for another Visual Studio edition or a clang-format on `PATH`. Run `python tools/check_cpp_headers.py` to check C++ filenames, matching source headers, first includes, and include-only stubs. The Release CTest suite also runs the include and SDK export boundary check with the configured Qt kit.

## Coding agents

[Codex](docs/codex-setup.md), [Antigravity](docs/antigravity-setup.md) and [Claude Code](docs/claude-setup.md) share [repository instructions](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/main/AGENTS.md). [Choose the workflow](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/docs/agents/workflow.md#choose-the-workflow) by impact. One agent can correct a README typo and check the result. Every feature and bug fix still requires a builder to [demonstrate a failing test](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/.agents/skills/smartflow-sandbox-tdd/SKILL.md) before implementation. A separate reviewer checks the final diff and results, except for very small fixes.

Use [orchestration](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/.agents/skills/smartflow-sandbox-orchestrate/SKILL.md) for risky changes such as project storage or when several owners depend on one another. [Read-only testers and reviewers](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/docs/agents/workflow.md#read-only-assignments) inspect trial results and diffs. The primary agent runs the app and any checks requiring writes.

The [pinned agent configuration](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/docs/agents/template.lock.toml) comes from the private `agents-config-template` repository. Edit the [project notes](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/main/docs/agents/project.md) for native testing and local rules. Run `python -B tools/agent_config/verify.py` and the [setup checks](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/docs/agents/workflow.md#maintain-this-setup) with Python 3.11+. Verification works offline. See [updating the shared configuration](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/tools/agent_config/README.md#compare-and-update-projects) for release changes.

Run `python tools/agent_usage.py --codex` to see [Codex agent time and token use](docs/codex-setup.md#see-time-and-token-use) for this checkout. Omit `--codex` for the [Claude Code report](docs/claude-setup.md#see-time-and-token-use). Both accept `--since YYYY-MM-DD`.

## Guide publishing

The interactive guide is included in installs and works offline from [its source folder](docs/guide/). To publish it with GitHub Pages, configure Pages to deploy from `main` and `/docs`. The published guide is available at the site's `/guide/` path after deployment.
