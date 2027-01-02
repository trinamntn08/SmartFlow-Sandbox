# Reference comparison and verification

See the [workspace Log checks](#workspace-log-verification) and [single component definitions](#single-component-definitions) for recent changes. The comparison screenshots show the earlier builds used for the reference comparison.

## Portable scheduling

At [0b5bd78](https://github.com/trinamntn08/SmartFlow-Sandbox/commit/0b5bd7866b9516ae1f2df082388bfe382f4e66b6), Windows Release passed all ten default CTest suites, including [portable-run](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/tests/core/portableRun.cpp). The installed Qt host passed `--verify`. The installed Python tests passed all 29 cases with each interpreter, and the example passed.

Run these checks from a source checkout. The installed SDK omits the portable test sources and compiler script.

1. After the [Windows build](../README.md#build-and-launch-on-windows), run `ctest --test-dir build -C Release -R '^portable-run$' --output-on-failure`. The native test checks early delivery, stop, stale events, typed ports, failure propagation and graph limits.
2. [Build the module and run the Node test](../README.md#build-the-webassembly-coordinator). For this revision Zig 0.14.1 produced 25,614 bytes with SHA-256 `ac29b7acd267bf71197a94e88f47a3f2f2bbdef03f17777a81b93ab0263e6c39`.
3. In a browser module, import `proof` from [tests/portable.mjs](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/tests/portable.mjs) and call `await proof(bytes)` with the module bytes. For offline WebView verification, package the script and bytes as local assets and disable networking before launch.

Node, Chrome and an offline Android 35 emulator produced the same traces. Double emitted `[2,4,6]` while Count ran. Stopping after the first value yielded only `[2]` and a fresh run yielded `[2,4,6]`. The failure case returned `[3,2,5,2]` in node order. The source failed, the optional consumer succeeded, the required consumer was blocked and the independent operation succeeded. The Android trial covered an emulator only. See [ABI state codes](integration.md#external-event-loop-and-webassembly) and the [integration record](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/docs/agents/portable-scheduling.md).

## Visual comparison

The SmartFlow Sandbox window opens with a 1080 × 720 client area, and [tests/desktop.py](../tests/desktop.py) captures native screenshots at that size. The SmartSmash references use a 1440 × 940 client area. The native screenshots below were captured at 1440 × 940 before the default size changed; run `tests/desktop.py` to regenerate them at 1080 × 720. The reference shows its bundled near-side players workflow. The native application shows a number source and scale operation. The default layouts use the same 56/63 divider settings and 75% zoom. Both edited layouts show the inspector in the upper-right, the viewer in the lower-right, 59/60 dividers and 53% zoom.

| Workspace | SmartSmash in Chrome | Installed Qt desktop |
| --- | --- | --- |
| Default | [Default reference screenshot](images/reference-default.png) | [Default native screenshot](images/native-default.png) |
| Edited | [Edited reference screenshot](images/reference-edited.png) | [Edited native screenshot with completed run](images/native-edited.png) |

## Earlier Windows checks

| Area | Evidence |
| --- | --- |
| Graph editing | Qt input events pan and zoom the canvas, open its context menu, insert a node at the transformed point, drag a connected node, remove it and undo/redo. A rendered-pixel check follows the wire midpoint while the node is moving, after release, and after undo. Tests also compare stored positions and endpoint pairs and protect the final node. |
| Connections and parameters | A rejected self-cycle keeps the original wire. Dropping an existing wire on empty canvas disconnects that input only. The workspace widget tests verify fan-out, cancellation and undo/redo. Inspector disconnection and canvas reconnection use the same endpoints. Algorithm switching retains node identity and wiring. Entering an invalid numeric draft displays an error and keeps the previous value. |
| Files and library | The Qt File and Graph > Workflows menus open actual file dialogs. A graph with an existing graph ID is imported, named, exported, reopened and undone. Full workspace export matches the workspace widget document. A second workspace widget recovers the named entry. |
| Project files | Core tests wrap both reference workspaces into one-graph projects and get the same workspace back, keep unknown keys at every level of a two-graph project, bound imported coordinates and refuse duplicate graph IDs. The Qt suite saves and reopens a two-graph project, switches graphs through the header's Graph menu, keeps one undo history per graph, restores the project from the recovery file, migrates a version-1 recovery file and rejects a graph whose ID belongs to another graph. Python runs a graph selected from a project. |
| Workspace recovery | A cancelled background drag produces zero document changes, a completed drag produces one. Three wheel steps reach 53% from 75%. Layout, positions, selection and viewport survive reopening. Corrupt recovery data reports a warning. A stale window cannot replace a newer saved workspace. |
| JSON interoperability | At the time of this check, the reference UI exported default and edited workspaces using graph schema version 1. The committed [default](../tests/fixtures/reference-default.json) and [edited](../tests/fixtures/reference-edited.json) fixtures have since been adapted to schema version 2. Qt opened the latter, retained its unregistered step types, blocked execution, panned 45 pixels, and exported it. The original Chrome builder opened and re-exported the Qt file. Parsed JSON compared equal for the entire workspace, including seven nodes, fourteen edges, parameters, versions and viewport. |
| Execution | Core tests cover validation, cached reruns, intermediate producer values, downstream inspection previews and final results. They also cover the parallel scheduler: reentrant steps overlap up to the thread budget, the default policy and a shared resource name keep steps apart, a failure skips only its consumers in both modes, several outputs are wired by port and cached with their step, progress only moves forward and can be reported from an operation's own thread, previews follow the same policy as the steps, sequential order is unchanged, and a parallel run cancels cooperatively without starting a waiting step. A Python test checks that two worker processes overlap in Parallel mode and not otherwise. The Qt suite checks a mixed graph, cooperative cancellation, a responsive UI timer, superseded runs, Gantt selection and Python exception reporting. |
| Scheduling in the workspace widget | The Qt suite checks that the mode, thread and live-update controls follow the options and the API, that changing them during a slow run cancels it, that two Python steps run at once in Parallel mode, that progress yielded from Python reaches the snapshot, that live updates start one run after several quick edits and never overlap a run that is still ending, that a failed step shows its consumer as skipped while another branch completes, and that a step with several outputs is wired and run from the canvas. It also checks that a run superseded by an edit keeps the steps it had completed, that a manual run waits for a job that is still ending, that a cancelled live run stays cancelled until the next change, and that a workspace widget can be deleted with a typed thread count, a pending live run or a job in flight. |
| Installed Windows app | Windows UI Automation launched the packaged executable in a fresh profile. Run produced 21. The test edited the canvas and dividers, swapped panels, closed the process, reopened it at 53% and ran it again. The screenshots come from the installed window. |
| External C++ and Python | A separately configured application uses `find_package(SmartFlow)`, links against the install, embeds the widget and runs its own greeting step. An external Python process registers an offset step and receives 12. Python integration tests also execute the bundled interpreter and verify that an unknown step type blocks every node. |

A second source tree contained only this repository's deliverables. Its parent contained neither reference checkout. It was configured into a fresh build directory using the Qt kit and system Python, built in Release, tested with CTest and installed into its own prefix. All three CTest suites and all three installed Python checks passed there. The independently installed desktop executable also passed the same run, edit, close, reopen and rerun sequence from that directory. The original checkouts stayed in their original locations.

The original checks ran with Visual Studio 2022/MSVC 19.37, Qt 6.11.1, CMake 3.23.0, packaged CPython 3.10.5, and an external Python 3.13.14 host. The project-file checks ran on a second machine with MSVC 19.51, Qt 6.8.3, CMake 3.30.5 with Ninja, and CPython 3.12.10: all three CTest suites, the installed Python checks, the external Qt host, and a native journey driven through Windows UI Automation that opened a two-graph project, ran it, switched graphs, closed, reopened on the same graph and ran again. The execution-engine checks ran on the same machine: the three suites, the installed Python checks including overlapping Python workers, and the external host. In the installed window, switching live updates on ran the graph and showed 21 without pressing Run. With keyboard input in the build-tree window, Parallel mode with four threads ran, a changed factor updated the result by itself, and undo restored it. A scratch host with slow, failing and three-output steps showed percentages, ready and skipped states, a cancelled run after a thread change and every output port. In that check the mode selector did not change when its item was selected through UI Automation alone; keyboard input changed it. `tests/desktop.py` and the screenshots were not repeated there. Desktop observation used Windows UI Automation and a targeted window capture. These checks cover this Windows machine. A clean-machine installation and other operating systems have not been tested.

## Issue 1 integration checks (2026-12-04)

The [issue 1 integration record](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/docs/agents/archive/issue-1-integration.md) identifies the three source attachments and the corrections made during review. This checkout was configured and built in Release with Visual Studio 2022/MSVC 19.37.32825, Qt 6.11.1 and CMake 3.23.0. All three CTest suites covering the core, workspace widget and Python host passed after the corrections. The workspace widget suite includes five new Use mode journeys covering control editing and rejection, undo/redo, layout and recovery, tool/output selection, per-port previews, pending-edit lifetime across graph/document replacement, teardown, failure, cancellation and unavailable registrations.

The core regressions check exposed preview aliases, unsupported instance versions and mismatched identities, missing interface targets including unwired outputs, and effective control overrides against expanded execution. The suite still covers fixtures derived from the reference exports. Component checks also cover collapse/expand, per-step caching, scoped reports, library changes and nested-component rejection.

Installation to `out` succeeded. All six installed Python-host tests passed under both external CPython 3.13.14 and bundled CPython 3.10.5, including overlapping Python workers and component execution. The installed Python example returned `{"offset": 12, "source": 7}`. The external Qt host was configured against the installed package, rebuilt in Release and exited successfully with `--verify`.

The installed native app was observed with an isolated profile. Opening the component example with `--use` produced 42; changing its first factor to 4 produced 56. Undo restored 3 and redo restored 4. Closing and reopening with only the profile restored Use mode and the edited factor, and rerunning produced 56. Switching back to Build displayed the component and the Gantt rows for its inner steps. Expanding it retained the wiring and edited factor, ran to 56 as separate steps, and one undo restored the instance and its wiring. Captures are retained locally under `build/issue-1/`: `installed-use-edited.png`, `installed-use-recovered.png`, `installed-expanded.png` and `installed-build-restored.png`. The experimental app was closed afterward.

The scripted `tests/desktop.py` journey and the original comparison screenshots were not repeated for this integration. These checks do not establish clean-machine or other-platform compatibility.

## Compact toolbar and app icon checks (2026-12-04)

The [toolbar task record](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/docs/agents/archive/compact-toolbar.md) covers the compact Graph menu, Run settings popup and application icon. Release build and all three CTest suites passed after review corrections. The workspace widget regression checks a 40px header with 32px controls at 1000px and 1440px window widths, including an 80-character graph ID, checked graph switching, nested workflow selection and menu closure, Use-mode action visibility, settings keyboard navigation, typed thread edits, dismissal, and Run/Cancel accessibility.

The installed six-test Python suite, installed Python host example, and external Qt host verification passed. The icon's SVG source, 512px PNG and nine-size ICO are in `resources/icons/`. The standalone executable embeds its PNG for Qt windows and its ICO for Windows. Read-only Windows resource inspection found all nine icon sizes, and Windows extracted the correct 16px and 32px icons from the rebuilt executable.

Installed native observation confirmed the compact header, long-name elision, titlebar/header icons, Graph menu grouping and selection of the Number scale workflow. Run settings retained its form while the execution dropdown opened and closed with Escape; Parallel selection, committing Threads 4, and outside-click dismissal were observed. Captures are under `build/compact-toolbar/native-{main,settings,graph-menu}.png`. The automation helper made native owner-button dismissal and focus-return edge checks inconclusive; these are covered by offscreen regressions and are not claimed as passed natively. The experimental app was closed. Original comparison screenshots and clean-machine/other-platform checks were not repeated.

## Workspace refactor checkpoint (2026-12-05)

The Release build and all four CTest suites passed on Windows with MSVC 19.37 and Qt 6.11.1. The source checks passed for the C++ header pairs, agent setup and documentation links. [December 5 walkthrough checkpoint](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/docs/agents/archive/workspace-refactor-wip.md)

The installed app produced `21` in the Number scale demo. The desktop test verified 53% canvas zoom, divider changes, an inspector panel swap, recovery after reopening, and a successful rerun. The external Qt host built against the installed SDK and passed `--verify`. All nine installed Python host tests passed, and the installed Python example returned `{"offset": 12, "source": 7}`.

## Refactor review follow-up (2026-12-07)

The Windows x64 Release build passed all four CTest suites with MSVC 19.37 and Qt 6.11.1. Targeted workspace tests covered interrupted wire drags, image decoding and painting, desktop options, and version-1 fixture round-tripping. The C++ header and agent setup checkers passed. A fresh install contained eleven public headers and nine declaration headers. Each public header compiled independently against the installed CMake package. All nine installed Python tests passed with both system CPython 3.13 and bundled CPython 3.10, and the Python host example returned `{"offset": 12, "source": 7}`. [Issue #2](https://github.com/trinamntn08/SmartFlow-Sandbox/issues/2)

Native canvas checks used an isolated data directory. Wiring, disconnecting, undo, and keyboard traversal worked. A second mouse button left the active drag intact. Opening a context menu or activating another window during a wire drag left the next click on an input free of a stale connection. In Use mode, editing the component factor from 3 to 4 changed the result from 42 to 56. Undo and redo restored each factor, and reopening recovered factor 4 and reran to 56.

The installed image demo showed three contours and the expected pixels after five rapid output changes. The workspace test checks that the Viewer displays its decoding status and hides the previous image and summary until the selected output is ready. The installed desktop script passed the Number scale result of 21, 53% zoom, divider edits, inspector swap, recovery, and rerun. Its captures use the 1080 × 720 client area. The external Qt host built against the fresh install and exited successfully with `--verify`.

## Refactoring verification (2026-12-13)

Final verification covers implementation through `badf4a7`. It used Windows x64, MSVC 19.37, Qt 6.11.1 and a fresh Release installation. The public header paths and version-1 fixtures were unchanged at this checkpoint. [Integrated checkpoints](roadmap.md#integrated-checkpoints) · [Local measurements](roadmap.md#local-measurements)

| Area | Result |
| --- | --- |
| Release | `core`, `workspace`, `python-host` and `cpp-headers` passed in 40.56 s with the final Python worker. The broader installed workspace journey ran before the final Python loader correction with the same desktop executable and SDK binaries. |
| Engine | Compared 162 CLI reports and 100 sequential progress and terminal snapshots with the retained baseline. Stable fields matched for the comparison cases. The new rejection tests separately cover invalid settled values, oversized saves and stale cache entries. |
| Packages | The installed Python suite passed 18/18 under each of external CPython 3.13.14 and bundled CPython 3.10.5. The host example returned source 7 and offset 12. All 625 bytecode entries were checked against their matching sources in the bundled standard library ZIP. A separate relocated 3.13 runtime passed source, import, UTF-8 and worker checks. |
| Worker | Exercised trusted paths, stale timestamp bytecode, package-relative imports, same-name module conflicts, ordered progress and previews, worker failure followed by fresh invocations, cancellation and shutdown. |
| C++ hosts | Compiled all 11 installed headers individually and the plan example. Built and ran the external workspace widget with `--verify` and a Flow-only host with Qt Gui, Widgets and Concurrent discovery disabled. Tested repeated, optional and unsupported component requests. |
| Native workspace widget | Verified result 21, layout and restart, parameter focus through undo and redo, Viewer and timeline, image preset with three objects, separate graph histories, explicit save and open, named import and reload, 64-bit component updates and removal, and close during a run. |
| Recovery | Verified stale-window refusal, startup warnings through a completed run, preservation of unreadable bytes, an oversized edit followed by a successful retry and a recovered result of 35. |

These are local Windows checks. They do not establish clean-machine deployment, runtime behavior on Python 3.9 or performance on other systems. The installed desktop check below repeats the core layout and recovery journey. Additional native observations used isolated profiles and local automation. The comparison and measurement tools are linked from the roadmap.

## Workspace refactor follow-up (2026-12-16)

The follow-up started from `a178228` and its application changes landed at `5e67828`. The Windows x64 Release build passed all five CTest suites with MSVC 19.37 and Qt 6.11.1. The fresh installation passed the native layout and restart journey, 20 installed Python tests under each interpreter, and the external Qt host. Eleven public headers compiled independently, and seven CMake discovery cases passed from the relocated SDK. The direct runner comparison matched 162 stable reports against the retained baseline. The task record maps the 26 cards to their behavior, evidence and stress measurements. [Workspace follow-up](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/docs/agents/archive/workspace-follow-up.md)

## Issue #3 schema 2 integration (2026-12-24)

The port started from `7211267` and includes the existing `RunMode` rename. Code at `047d43a` built in Release on Windows x64 with MSVC 19.37 and Qt 6.11.1. All six CTest suites passed in 54.27 seconds. The area-based workspace suite retains 88 pre-existing test functions and adds 18 for the issue and custom Viewer lifetime. It covers proportional wheel events, keypad Enter, timeline interactions during progress, recovery, and validation display. The new `workspace-state` suite verifies the headless edit and startup paths. [Issue #3](https://github.com/trinamntn08/SmartFlow-Sandbox/issues/3)

The installed runner matched 162 stable CLI reports against the retained schema 2 installation. The installed Python suite passed 20 tests under both system and bundled Python. The external Qt host built against the refreshed installation and passed `--verify`. Agent setup, public header and include-boundary checks passed.

The installed desktop produced 21 and passed layout, zoom and restart checks. In Use mode, editing the first factor changed the result from 42 to 56. Undo and redo restored each factor, and reopening recovered factor 4. In Build mode, the component dialog opened and Cancel preserved the project. Expanding the component and selecting the second timeline row showed 56, and Undo restored the component. Run settings accepted Parallel with four threads and dismissed with Escape. The native file picker refused a JSON array, retained the runnable graph, and summarized eight validation issues after opening a structurally valid graph with missing registrations.

The wheel regressions use simulated deltas. A physical precision trackpad and a screen reader were unavailable for native checks. All eight pages of the refreshed architecture PDF were rendered and reviewed.

## Single component definitions

The integration started from `main` at `25a7ca2`. The attachment describes unpublished commits, so the changes were implemented and verified against this checkout. The existing main history accounts for the attachments from issues #1 through #3. [Issue #4 change record](https://github.com/trinamntn08/SmartFlow-Sandbox/issues/4)

The Release build at `2c9ce38` used Windows x64, MSVC 19.37 and Qt 6.11.1. All six CTest suites passed in 52.30 seconds. Both system and bundled Python passed all 21 installed host tests. The external Qt host passed `--verify`, and the headless Flow consumer linked with Qt Core alone. It exercised the installed storage header and preserved existing function pointer signatures.

The candidate runner matched 162 stable CLI reports against the retained issue #3 install. The headless storage probe completed 300 project and 1,200 portable graph round trips. Its 128-instance project with eight definitions shrank from 118,332 bytes to 28,525 bytes in compact JSON.

The installed desktop saved a version 2 project, refused removal of the component used by `component-demo`, opened a conflicting definition with a new ID, and verified the compact recovery file before undoing the import. Importing the missing definition in a separate profile enabled the graph to run to 42 and produced a portable diagnostics export. The standard desktop check also restored its edited zoom and layout after restart and reran Number scale to 21.

The agent setup checker, C++ header checker and Qt include/export boundary checks passed. The agent checker also rejected a wrong-case filename, a missing folder, an unmatched glob and a missing Claude file-read rule in temporary fixtures.

All 29 pages of the refreshed architecture PDF were rendered and reviewed. Its code and fixture links point to the verified implementation commit.

## Issue #5 integration

The integration started from `main` at `74f0322`. The third attachment includes the build changes and interactive guide from the first two files. The typed registry, inspector Method selector, build cleanup and guide landed at `0872649`. Graph schema 2, the persisted `algorithm` reference and project versions 1 and 2 remain supported. C++ and Python hosts use the new registration declarations. [Issue #5](https://github.com/trinamntn08/SmartFlow-Sandbox/issues/5)

| Check | Result |
| --- | --- |
| Release build | Visual Studio 2022, Windows x64, MSVC 19.37, Qt 6.11.1 and CMake 3.23. The build script configured, built, tested and installed the app. No compiler warnings. |
| CTest | All six Release suites passed in 51.13 seconds. |
| Installed Python and C++ hosts | All 22 Python tests passed with both the system and bundled interpreters. The Python example returned 12 and 7. The external Qt host passed `--verify`. The headless Flow consumer built against the install, and a version 1.0 Flow-only package request succeeded with Qt Core alone. A major version 2.0 request was refused. |
| Runner comparison | All 162 stable CLI reports matched the prior install. |
| Installed desktop | Number scale produced 21 with the Python method. Switching to C++ preserved wiring and supported undo and redo. Factor 4 produced 28, including after reopening. Unsupported recovery data was backed up byte-for-byte. The standard desktop check also passed zoom, panel layout and restart checks. |
| Interactive guide | In Chromium at 1440 × 950 and 375 × 812, all 93 topic links, nine tour steps, three screens and 12 overlays loaded. Search, keyboard focus, menus and invalid address handling passed offline. |
| Debug deployment | The fresh Debug install contained Qt's Debug DLLs and Windows platform plugin. The installed runner returned 21 and the native desktop smoke test passed, including restart. |
| Incremental Python staging | After the fix at `cf632ff`, repeated builds kept the runtime stamp. Switching from Python 3.10.5 to 3.13.14 replaced the runtime with the new interpreter and one matching standard library archive. |
| Architecture PDF | All 35 pages were rendered and reviewed. The 16 source destinations resolve against the verified code. |

## Linux support verification

The Linux port was tested on Debian 13 x86-64 with GCC 14.2, Qt 6.8.2, CMake 3.31.6, and Ninja 1.12.1. All six CTest suites passed. The Python host suite also passed from an install prefix containing spaces, with 21 tests passing and the Windows private-runtime test skipped. The installed runner reported a missing interpreter when `PATH` lacked `python3`. The installed Python example returned `{"offset": 12, "source": 7}`.

The installed Qt host passed `--verify` under Xvfb, and the headless Flow consumer built and ran with Qt Core alone. All 162 stable runner reports matched between the Linux build tree and install. The installed Qt desktop produced 21 with the Python method, then 28 after changing the factor to 4. Switching to C++ and reopening the app preserved the factor and produced 28 again.

The native CI workflow runs Debian and Windows builds, CTest, and installed SDK checks. It also launches the installed Windows desktop, verifies Number scale returns 21, and checks that the window closes cleanly.

## Workspace Log verification

The Log was tested on `codex/log-integration` from `ffaf089` with Debian 13, Qt 6.8.2 and a Linux Release build. The new [state tests](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/tests/workspaceState.cpp) and [widget tests](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/tests/workspace/log.cpp) first reproduced the missing history and controls. Additional failing cases exposed a downstream skip appearing before its cause and a missing pause indicator. An independent reviewer found that returning to a hidden host tab left the run filter and Follow position stale. The regression test now checks both after a second run while hidden. All five state and seven widget Log tests passed after the fixes.

A separate Qt host ran two workspaces concurrently with 32 steps each, parallel execution and public widget signals blocked. Each retained its own latest 2,000 entries. After a hidden workspace lost the selected run to eviction, showing it again restored the full list and scrolled to the latest entry. Closing the workspaces during execution preserved the host's Qt message handler.

The installed app ran under Xvfb with separate `SMARTFLOW_TEST_DATA_DIR` profiles. The [native screenshot](guide/images/log.png) shows Number scale at the default 1080 × 720 size.

| Action | Observed result |
| --- | --- |
| Open Log, run Number scale and press Enter on the source step | Viewer changed from 21 to 7. The graph, inspector and Gantt selected the source. |
| Pause, rerun and filter by selected node | The Gantt reported cached steps. Log kept the first run's matching rows visible until Resume. |
| Search for `reused`, select the second run, export and clear | The UTF-8 file contained one source entry. The Log emptied and the result and Gantt remained visible. |
| Launch `--use out/examples/component.project.json`, run and filter by selected node | The output was 42. Log showed the four transitions for `tool.first` and `tool.second`. Pressing Enter on a source row kept the component selected. |

All six CTest suites passed. The installed Python suite passed 21 tests and skipped the Windows private-runtime check. The installed Python example returned `{"offset": 12, "source": 7}`, the external Qt host passed `--verify`, and all 162 runner reports matched between the build and install. The Windows desktop automation was outside this Linux check.

## Reproduce the checks

Use a configured build directory for each worktree and toolchain. Build the target for the behavior you are editing and run its CTest group. For example, after configuring the Windows Release build:

```powershell
cmake --build --preset release --target core-test windows-hidden-desktop
ctest --preset release -R '^core$' --no-tests=error
```

On Linux, build the same test target with `cmake --build --preset linux-release --target core-test` and use the Linux test preset. Use the [checks by change](../AGENTS.md#checks) for workspace, log, Python and SDK changes. Run the full Release suite before completing an app change. The Windows build and launch script also installs the application and is useful when checking the installed tree.

GitHub Actions keeps source checks active on PRs and pushes to main. It selects native and portable jobs from the paths that changed. Workflow edits and unknown paths select the full set, as do manual and weekly runs. Windows caches Qt and runs an installed desktop smoke test on native changes. Linux reports compiler cache hits and updates that cache from main. The installed Python and Qt SDK checks run for changes that can affect those packages and during the full runs.

On Linux, follow the [Linux build and install instructions](../README.md#build-and-launch-on-linux), then run the installed Python suite and the [external Qt host](integration.md#embed-the-workspace-widget-in-a-qt-application):

```bash
ctest --preset linux-release
python3 build/install/tests/test_python_host.py build/install -v
PYTHONPATH="$PWD/build/install/python" python3 build/install/examples/python_host.py
```

To compare two builds or installations on the same platform that support graph schema version 2, run `python tools/compare_reports.py <baseline-prefix> <candidate-prefix>` from the checkout. The [comparison tool](https://github.com/trinamntn08/SmartFlow-Sandbox/blob/0b5bd7866b9516ae1f2df082388bfe382f4e66b6/tools/compare_reports.py) sends the same 81 graphs to both runners in sequential and parallel modes. It checks all report fields except the generated run ID and elapsed, ready, start and finish times. Cases include a component with a Python step, independent branches, invalid registrations, duplicate nodes and wires, bad interfaces and 60 seeded cyclic graphs.

Run the Release configure, build, CTest and install commands in the [README](../README.md). CTest runs `core`, `portable-run`, `log`, `log-panel`, `workspace-state`, `workspace`, `python-host`, `cpp-headers` and `boundaries`. On Windows, `hidden-desktop` also verifies the launcher. With `-DSMARTFLOW_CRASH_REPORTS=ON`, `log-crash` crashes test programs on purpose. The Qt suite uses the offscreen platform so it can also run unattended. Without a console, set `QT_FORCE_STDERR_LOGGING=1` to see the output of a Qt test. These commands exercise the installed package on hidden Windows desktops.

```powershell
$runner = '.\build\Release\windows-hidden-desktop.exe'
& $runner (Get-Command python.exe).Source build/install/tests/test_python_host.py build/install -v
& $runner .\build\install\libexec\python\python.exe build/install/tests/test_python_host.py build/install -v
$env:PYTHONPATH = (Resolve-Path build/install/python).Path
& $runner (Get-Command python.exe).Source build/install/examples/python_host.py
```

For a source-only check from a configured build, run `ctest --test-dir build -C Release -R '^(cpp-headers|boundaries)$' --output-on-failure`. The boundary check uses the configured Qt kit to recognize Qt headers and inspects the SDK export declarations. The installed consumer checks still exercise the actual package.

Build the external Qt host with the commands in [host integration](integration.md). To verify it on a hidden desktop, pass its executable and `--verify` to `$runner`. To repeat the installed native smoke test locally using the Visual Studio Release build, use a project-local Python environment and the same launcher as CI.

```powershell
python -m venv build/desktop-tools
& .\build\desktop-tools\Scripts\python.exe -m pip install pywinauto "pillow>=12.1"
& .\build\Release\windows-hidden-desktop.exe .\build\desktop-tools\Scripts\python.exe tests/desktop.py build/install/bin/smartflow-sandbox.exe build/desktop-smoke --smoke
```

The smoke test checks that Number scale returns 21 and the application exits cleanly. The launcher keeps the current desktop active and returns the test's exit status. Windows must allow the runner to create desktops in its window station. A launch failure is reported as a failed test.

The full layout and screenshot check uses keyboard and mouse input on the active desktop. Run it in an interactive Windows session.

```powershell
& .\build\desktop-tools\Scripts\python.exe tests/desktop.py build/install/bin/smartflow-sandbox.exe build/desktop-images
```

To retain the Qt round-trip result for inspection, set `SMARTFLOW_ROUNDTRIP_FILE` to an absolute output filename and rerun `ctest --test-dir build -C Release -R workspace --output-on-failure`. The original reference workspace widget uses an earlier graph schema. The normal build and test suites use the committed fixtures.

## Behavior differences

- The sandbox registers numeric steps and a still-image contour demo. Sports-specific media processing and results belong to a host. Loading a version-2 sports workflow preserves its document and displays the unavailable step type IDs.
- The Qt workspace widget uses native menus, fields, file dialogs and keyboard focus. The graph cards, Bézier wires, zoom factors, default panel slots and divider bounds follow the browser reference. Font rasterization and native control metrics vary with the Windows setup.
- Desktop autosave writes the whole project atomically after each committed edit. Concurrent windows use a file lock and compare presence and revision. Files without a revision must match the bytes seen at startup. A stale window can save its current work under another filename. Recovery accepts a workspace or project with version-2 graphs. An older graph version is reported as unreadable. For malformed input within the size limit the workspace widget attempts an atomic backup to `workspace.json.unreadable`. Files that cannot be read within the limit block recovery writes and leave existing backups untouched. A project keeps its own ID when its only graph is replaced.
- Execution runs one step at a time by default, or every ready step within a thread budget in Parallel mode, with cached outputs, per-node timings and progress, provisional output events, and lightweight downstream previews. A failed step skips its consumers and the other branches finish; earlier builds stopped at the first failure. The reference's optional overlapping streaming-consumer scheduler is outside this implementation. Scheduling choices are not saved with the project. A Python operation runs in a child process with JSON payloads, and native work uses cooperative cancellation.
