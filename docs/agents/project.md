# SmartFlow Sandbox project instructions

Use the [repository map](../../AGENTS.md#repository-map), [compatibility rules](../../AGENTS.md#compatibility-and-behavior) and [checks](../../AGENTS.md#checks). Open [host integration](../integration.md) for public interfaces and [verification](../verification.md) when repeating or recording a check. Keep one [task record](handoff_template.md) in ignored `.tmp/` for dependent changes or a handoff. Name the file for the branch and update it in place. Leave historical records in `docs/agents/archive/` unchanged.

## Build directories

Keep local build and install output under `build/`. If you add the shared [compiler cache preset](../../tools/agent_config/README.md#reuse-compiled-objects), set its `binaryDir` to `${sourceDir}/build/agent-release`.

## developer

### UI

Own the assigned files from the UI row of the [repository map](../../AGENTS.md#repository-map) and their tests. Reuse Qt widgets and retained document commands. Coordinate public headers, graph schemas, shared workspace widget state, persistence and runner changes. Build Release and run the [workspace CTest checks](../../AGENTS.md#checks). Observe the native journey using a fresh `SMARTFLOW_TEST_DATA_DIR`. Check undo, redo and recovery. Browser checks cannot verify native behavior.

### Domain

Own the assigned files from the domain rows of the [repository map](../../AGENTS.md#repository-map) and their tests. Coordinate public headers, graph schemas, widget state and build changes. Preserve schema 2 with `stepType`, unavailable registrations, cache context, cancellation and settled versus provisional output behavior. Build Release and run the core and python-host CTest checks where applicable. Include workspace checks for integration changes. Verify the installed Python package and external Qt host for public SDK or packaging changes.

### Acceptance tests

Use assigned paths in `tests/`. Pair `tests/core/` with `tests/workspace/` when runner failure affects the interface. Leave build registration to the primary agent. Serialize builds and tests that share a directory or native desktop.

## tester

### Domain trials

Start with a working graph. Vary wiring, unavailable operations, cache inputs, cancellation and superseded runs where relevant. Check that previews never replace settled outputs. Compare retained data, results and diagnostics.

Specify the inputs and expected results for the primary agent to run. Inspect the returned graph, diagnostics and trial logs using [read-only access](workflow.md#read-only-assignments).

Exercise nested older schemas, component IDs across save and reopen, cancelled or superseded runs and Python failures where affected. Compare retained JSON, per-port results and diagnostics. In [Number scale](../../README.md#your-first-run), check that 7 times 3 gives 21. Change the factor to 5 and expect 35. Try an invalid connection, compare the retained wiring and IDs with the pre-edit graph and rerun.

### UI trials

Vary focus, invalid edits, workflow switches, undo and redo, rapid reruns and cancellation where relevant. Compare the interface with the saved document and current run. Check restore in the same isolated profile.

Ask the primary agent to run the native build with a fresh `SMARTFLOW_TEST_DATA_DIR` and disposable copies. Request the same factor edit in the native window and a run. Check 35, try a self-cycle and confirm that the original wire remains. Undo and expect 21, redo and expect 35. Compare the supplied inspector, canvas, Viewer and Log evidence with the current run. Check recovery after the primary reopens the same isolated profile.

## reviewer

Trace graph and workspace compatibility, native interactions, undo and redo, atomic recovery, Qt ownership and UI thread boundaries, execution, cancellation, cache identity, Python transport and SDK packaging where affected. Record native, offscreen and source-only results separately. Require direct native observations for desktop behavior.
