# Reference comparison and verification

## Visual comparison

Both pairs use a 1440 × 940 client area. The reference shows its bundled near-side players workflow. The native application shows a number source and scale operation. The default layouts use the same 56/63 divider settings and 75% zoom. Both edited layouts show the inspector in the upper-right, the viewer in the lower-right, 59/60 dividers and 53% zoom.

| Workspace | SmartSmash in Chrome | Installed Qt desktop |
| --- | --- | --- |
| Default | [Default reference screenshot](images/reference-default.png) | [Default native screenshot](images/native-default.png) |
| Edited | [Edited reference screenshot](images/reference-edited.png) | [Edited native screenshot with completed run](images/native-edited.png) |

## Checks performed on Windows

| Area | Evidence |
| --- | --- |
| Graph editing | Qt input events pan and zoom the canvas, open its context menu, insert a node at the transformed point, drag a connected node, remove it and undo/redo. A rendered-pixel check follows the wire midpoint while the node is moving, after release, and after undo. Tests also compare stored positions and endpoint pairs and protect the final node. |
| Connections and parameters | A rejected self-cycle keeps the original wire. Inspector disconnection and canvas reconnection use the same endpoints. Algorithm switching retains node identity and wiring. Entering an invalid numeric draft displays an error and keeps the previous value. |
| Files and library | The Qt File and Workflow menus open actual file dialogs. A graph with an existing graph ID is imported, named, exported, reopened and undone. Full workspace export matches the editor document. A second editor recovers the named entry. |
| Workspace recovery | A cancelled background drag produces zero document changes, a completed drag produces one. Three wheel steps reach 53% from 75%. Layout, positions, selection and viewport survive reopening. Corrupt recovery data reports a warning. A stale window cannot replace a newer saved workspace. |
| JSON interoperability | The reference UI exported both [default](../tests/fixtures/reference-default.json) and [edited](../tests/fixtures/reference-edited.json) workspaces. Qt opened the latter, retained its unregistered contracts, blocked execution, panned 45 pixels, and exported it. The original Chrome builder opened and re-exported the Qt file. Parsed JSON compared equal for the entire workspace, including seven nodes, fourteen edges, parameters, versions and viewport. |
| Execution | Core tests cover validation, cached reruns, intermediate producer values, downstream inspection previews and final results. The Qt suite checks a mixed graph, cooperative cancellation, a responsive UI timer, superseded runs, Gantt selection and Python exception reporting. |
| Installed Windows app | Windows UI Automation launched the packaged executable in a fresh profile. Run produced 21. The test edited the canvas and dividers, swapped panels, closed the process, reopened it at 53% and ran it again. The screenshots come from the installed window. |
| External C++ and Python | A separately configured application uses `find_package(SmartFlow)`, links against the install, embeds the widget and runs its own greeting step. An external Python process registers an offset step and receives 12. Python integration tests also execute the bundled interpreter and verify that an unknown contract blocks every node. |

A second source tree contained only this repository's deliverables. Its parent contained neither reference checkout. It was configured into a fresh build directory using the Qt kit and system Python, built in Release, tested with CTest and installed into its own prefix. All three CTest suites and all three installed Python checks passed there. The independently installed desktop executable also passed the same run, edit, close, reopen and rerun sequence from that directory. The original checkouts stayed in their original locations.

The tests ran with Visual Studio 2022/MSVC 19.37, Qt 6.11.1, CMake 3.23.0, packaged CPython 3.10.5, and an external Python 3.13.14 host. Desktop observation used Windows UI Automation and a targeted window capture. These checks cover this Windows machine. A clean-machine installation and other operating systems have not been tested.

## Reproduce the checks

Run the Release configure, build, CTest and install commands in the [README](../README.md). CTest runs `core`, `editor`, and `python-host`. The Qt suite uses the offscreen platform so it can also run unattended. The following commands exercise the installed package:

```powershell
python tests/test_python_host.py out -v
$env:PYTHONPATH = (Resolve-Path out/python).Path
python out/examples/python_host.py
```

Build and run the external host with the commands in [host integration](INTEGRATION.md). To repeat the installed desktop check in an interactive Windows session, use a project-local Python environment:

```powershell
python -m venv build/desktop-tools
& .\build\desktop-tools\Scripts\python.exe -m pip install pywinauto "pillow>=12.1"
& .\build\desktop-tools\Scripts\python.exe tests/desktop.py out/bin/smartflow-sandbox.exe build/desktop-images
```

For an optional live comparison with the original web editor, set `SMARTFLOW_ROUNDTRIP_FILE` to an absolute output filename and rerun `ctest --test-dir build -C Release -R editor --output-on-failure`. Open the resulting workspace through the SmartSmash File menu, save it again, and compare the parsed JSON objects. The normal build and test suites use the committed fixtures.

## Behavior differences

- The sandbox registers numeric steps, two multiply algorithms, and a numeric viewer. Media selection, frame overlays and sports-specific results belong to a host. Loading a sports workflow preserves its document and displays the unavailable contract IDs.
- The Qt editor uses native menus, fields, file dialogs and keyboard focus. The graph cards, Bézier wires, zoom factors, default panel slots and divider bounds follow the browser reference. Font rasterization and native control metrics vary with the Windows setup.
- Desktop autosave writes each committed edit atomically. Concurrent windows use a file lock and revision check. A stale window can save its current work under another filename.
- Execution uses a sequential batch scheduler with cached outputs, per-node timings, provisional output events, and lightweight downstream previews. The reference's optional overlapping streaming-consumer scheduler is outside this implementation. A Python operation runs in a child process with JSON payloads, and native work uses cooperative cancellation.
