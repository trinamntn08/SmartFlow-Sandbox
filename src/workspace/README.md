# Workspace widget state, edits, and runs

The workspace retains the current project. It reads the active graph from that project and assembles workspace snapshots from the graph, its saved canvas view, and the shared panel layout. It receives commands from panels or an embedding host, applies accepted changes, and tells the panels what to refresh. The widget passes its nonvisual options through `WorkspaceStartup`. CMake compiles the state in the private `WorkspaceStateObjects` target with Qt Core and Concurrent and includes its objects in the widget library. [Workspace state](workspaceState.h) · [Build targets](../../CMakeLists.txt)

Try changing `scale`'s factor from `3` to `4` in the inspector. The edit adds to the active graph's history and clears the displayed run. Run again to get `28`. Undo restores the factor so the next run gives `21`. Selecting a node or panning updates the saved view. Undoing a workspace load restores the fields that it changed. Shared panel layout fields are restored only if they still match the value expected by the undo or redo entry. [History](workspaceHistory.cpp)

When you start a run, the workspace hands snapshots of the graph, registry and input context to a background job. Progress and results return to the UI thread, where the workspace checks that each report belongs to the current run. Clearing a report emits `lastRunInvalidated()` before replacement progress arrives. Cancel clears queued manual and Live requests as well as asking the current job to stop. Removing an inactive graph changes the graph menu while preserving the active run. [Run coordination](workspaceExecution.cpp)

## Start reading here

- [`workspaceEditing.cpp`](workspaceEditing.cpp) has `updateNode()` for parameter edits, `travel()` for undo and redo, and `publish()` for saving and notifying the UI.
- [`workspaceExecution.cpp`](workspaceExecution.cpp) has `begin()` and `finish()`. Follow the graph into the background job and the result back to the workspace widget.
- [`graphEdits.cpp`](graphEdits.cpp) prepares node and connection edits as graph values. [`cardGeometry.cpp`](cardGeometry.cpp) gives edits and the canvas the same card dimensions.
- [`workspaceState.cpp`](workspaceState.cpp) restores the project and library, then reports validation and recovery issues once the views are ready.
- [`workspaceRecovery.cpp`](workspaceRecovery.cpp) has `restore()` and `store()`. Follow the saved project between the workspace widget and the local recovery file.
- [`workspaceComponentCommands.cpp`](workspaceComponentCommands.cpp) handles component insertion, import and removal. Project reads and edits can report when an imported definition receives a new ID.
- [`workspaceWorkflowLibrary.cpp`](workspaceWorkflowLibrary.cpp) has `remember()`, which updates the file-backed library before publishing an entry to the session.

[Architecture walkthrough](../../docs/architecture.md#b7-a-run-end-to-end) · [Workspace UI](ui/README.md) · [Saved documents](../flow/persistence/README.md)
