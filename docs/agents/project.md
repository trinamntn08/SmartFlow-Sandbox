# SmartFlow Sandbox project instructions

Use the [repository map](../../AGENTS.md#repository-map), [compatibility rules](../../AGENTS.md#compatibility-and-behavior) and [checks](../../AGENTS.md#checks). Read [host integration](../integration.md) and [verification](../verification.md) for public interfaces and evidence. Keep one [task record](handoff_template.md) in `docs/agents/` for dependent changes or a handoff.

## ui-builder

Own assigned native Qt interface files, normally `src/workspace/`, `src/app/desktop/`, `src/app/demo/desktopDemo.*` and matching tests. Reuse Qt widgets and retained document commands. Coordinate public headers, graph schemas, shared workspace widget state, persistence and runner changes. Build Release and run the [workspace CTest checks](../../AGENTS.md#checks). Observe the native journey using a fresh `SMARTFLOW_TEST_DATA_DIR`. Check undo, redo and recovery. Browser checks cannot verify native behavior.

## domain-builder

Own assigned engine, persistence, SDK and runner files in `include/smartflow/` (except `include/smartflow/workflowWorkspaceWidget.h`), `src/flow/`, `src/runtime/`, `python/smartflow/`, `src/app/runner/`, `src/app/demo/` (except `desktopDemo.*`), `examples/` and tests. Coordinate public headers, graph schemas, widget state and build changes. Preserve schema 2 with `stepType`, unavailable registrations, cache context, cancellation and settled versus provisional output behavior. Build Release and run the core and python-host CTest checks where applicable. Include workspace checks for integration changes. Verify the installed Python package and external Qt host for public SDK or packaging changes.

## tdd-engineer

Use assigned paths in `tests/`. Pair `tests/core.cpp` with `tests/workspace/` when runner failure affects the interface. Leave build registration to the primary agent. Serialize builds and tests that share a directory or native desktop.

## graph-tester

Specify the inputs and expected results for the primary agent to run. Inspect the returned graph, diagnostics and trial logs using [read-only access](workflow.md#read-only-assignments).

Exercise nested older schemas, component IDs across save and reopen, cancelled or superseded runs and Python failures where affected. Compare retained JSON, per-port results and diagnostics. In [Number scale](../../README.md#your-first-run), check that 7 times 3 gives 21. Change the factor to 5 and expect 35. Try an invalid connection, compare the retained wiring and IDs with the pre-edit graph and rerun.

## workspace-tester

Ask the primary agent to run the native build with a fresh `SMARTFLOW_TEST_DATA_DIR` and disposable copies. Request the same factor edit in the native window and a run. Check 35, try a self-cycle and confirm that the original wire remains. Undo and expect 21, redo and expect 35. Compare the supplied inspector, canvas, Viewer and Log evidence with the current run. Check recovery after the primary reopens the same isolated profile.

## change-reviewer

Trace graph and workspace compatibility, native interactions, undo and redo, atomic recovery, Qt ownership and UI thread boundaries, execution, cancellation, cache identity, Python transport and SDK packaging where affected. Record native, offscreen and source-only results separately. Require direct native observations for desktop behavior.
