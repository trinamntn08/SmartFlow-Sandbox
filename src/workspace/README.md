# Editor state, edits, and runs

The workspace coordinates everything you are doing in the editor. It holds the current project and the view of its active graph, such as the selected node and canvas position. It receives commands from the panels or an embedding host, applies accepted changes, and tells the panels what to refresh.

Try changing `scale`'s factor from `3` to `4` in the inspector. The edit updates the active graph, adds to that graph's undo history, and clears the displayed run. Run again to get `28`. Undo restores the previous graph so the next run gives `21`. When the desktop editor has a recovery file, it also saves accepted changes there. Selection and viewport changes update the saved view, while graph edits have their own undo and redo history.

When you start a run, the workspace hands a graph snapshot to Flow on a background job. It brings progress and results back to the UI thread and checks that the report still belongs to the current run. If you edit the graph during a run, the editor can then ignore updates from the older graph.

## Start reading here

- [`workspaceEditing.cpp`](workspaceEditing.cpp) has `updateNode()` for parameter edits, `travel()` for undo and redo, and `publish()` for saving and notifying the UI.
- [`workspaceExecution.cpp`](workspaceExecution.cpp) has `begin()` and `finish()`. Follow the graph into the background job and the result back to the editor.
- [`workspaceRecovery.cpp`](workspaceRecovery.cpp) has `restore()` and `store()`. Follow the saved project between the editor and the local recovery file.

[Beginner architecture guide](../../docs/architecture-for-beginners.md) · [Workspace UI](ui/README.md) · [Saved documents](../flow/persistence/README.md)
