# SmartFlow Sandbox

A native Qt pipeline editor that can run on its own or inside a host application. The included workflow sends **7** from a C++ source into a Python multiply step. Press **Run pipeline** to see **21** in the Viewer. Select the scale step to edit its factor or switch its implementation to C++ with the same wiring.

![Installed native editor with the scale result and execution timings](docs/images/native-edited.png)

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

To use an isolated workspace profile or open a graph directly:

```powershell
& .\out\bin\smartflow-sandbox.exe --profile "$PWD/build/trial-profile" .\examples\number.workspace.json
```

## Edit a workflow

- Add a registered step from the chooser, or right-click the canvas to place it at the pointer. Drag nodes to move them. Drag the background or use arrow keys to pan. Wheel to zoom about the pointer, use the buttons to zoom about the center, or choose **Fit graph**.
- Drag an output to an input, click the output then the input, or choose a source in the inspector. Drag a connected input to rewire it. Choose **Disconnected** in the inspector to remove a wire. Port types, existing connections, and cycles are checked before an edit is applied.
- Select a node to edit its algorithm and parameters. **Delete** removes the selected node and its edges. Undo and redo retain node IDs, wiring, and positions. The editor keeps at least one node. The canvas also supports keyboard focus traversal and activation of headers and ports.
- Use each panel's selector to swap displays or add a closed display alongside the others. Drag a divider or focus it and use the arrow keys. The Viewer and Results panels can contain application-supplied widgets.
- Use **Workflow** to select a preset or import/export reusable graph JSON. **File** opens and saves full workspace JSON and exports transient run diagnostics. The sandbox stores named workflows and workspace recovery files in its local profile.
- The Gantt shows actual ready-queue and execution spans. Select a row to inspect that step. Run again to see cache reuse. Changing a graph invalidates its displayed run. A Python exception is reported on its node.

## Embed the editor or run a Python graph

C++ hosts use the installed CMake package and a `smartflow::Editor` widget. Python hosts register module-level functions and execute version-1 graphs through the same C++ runner. The [integration guide](docs/INTEGRATION.md) documents the public API, widget ownership, callback contracts, interpreter behavior and both working examples.

See [reference comparison and verification](docs/VERIFICATION.md) for paired screenshots, compatibility coverage, exact test commands, and differences. [Source provenance](docs/PROVENANCE.md) records both reference revisions.

## Coding agents

In the source checkout, [AGENTS.md](AGENTS.md) shares repository guidance across Codex/GPT, Gemini and Claude Code. The SmartSmash roles and delivery/review skills are adapted to this native Qt/C++ and Python project. Setup: [Codex](docs/codex-setup.md), [Gemini/Antigravity](docs/gemini-setup.md), [Claude Code](docs/claude-setup.md). Use the [shared workflow](docs/agents/WORKFLOW.md) and run `python tools/check_agents.py` (Python 3.11+) when updating the agent setup. Agent configuration, skills and checker are development files and are not included in the application install.
