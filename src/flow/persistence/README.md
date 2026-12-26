# What SmartFlow saves

This part of Flow reads, checks, and writes the JSON that describes graphs and their workspace widget views. It gives the workspace widget a project it can work with. When you open a single graph or workspace, `readProject()` wraps that data as an in-memory project with one graph.

## Compare the three number files

| File | What it stores | What to look for |
| --- | --- | --- |
| [number.graph.json](../../../examples/number.graph.json) | The workflow steps, settings, and wiring | `nodes` holds the source value `7` and factor `3`. `edges` sends `source.number` to `scale.number`. |
| [number.workspace.json](../../../examples/number.workspace.json) | One graph and the way it was displayed | `graph` is the same workflow. `positions` places the nodes, `selection` picks `scale`, and `viewport.scale` opens the canvas at 75%. `panels`, `column`, and `row` describe the panel layout. |
| [number.project.json](../../../examples/number.project.json) | One or more graphs, a component library, and saved views | `graphs` holds the same number graph. `components` is empty in this example. `workspace.active` selects the graph, `workspace.graphs` stores the view for each graph, and the panel layout is shared. |

Changing the factor changes the graph. Moving a box changes its saved position. Import bounds apply to the known coordinate fields. Opaque keys within the viewport and within positions for surviving node IDs remain in the saved view through pan and move operations. Running the graph produces `21` in a run report held by the workspace widget. Choose **File → Export diagnostics…** to save a report separately.

## Where recovery fits

The desktop app normally keeps `workspace.json` in its local app-data directory. Despite the filename, current recovery uses the project shape and adds an `autosaveRevision` so an older window can detect a newer save. The workspace widget saves after accepted changes and reads the file at startup. The write replaces the previous file only after the new data is ready. Single-workspace recovery files can also be opened if their graph uses schema version 2. [Desktop options](../../app/desktop/desktopOptions.cpp) · [Recovery](../../workspace/workspaceRecovery.cpp)

Named workflows use a separate `workspace.json.workflows.json` file. An imported graph can open and an export can succeed before writing its name to the library. If that optional write fails, the workspace widget reports the library problem. [File commands](../../workspace/workspaceFiles.cpp) · [Workflow library](../../workspace/workspaceWorkflowLibrary.cpp)

Project and recovery writes use `projectForFile()` to collect definitions in the version 2 project library. Version 1 projects with schema 2 graphs can still be read. Standalone exports put definitions in the graph's own list.

## Start reading here

- [`workspaceData.cpp`](workspaceData.cpp) has `readWorkspace()` for filling in display settings and `writeFile()` for saving a complete replacement file.
- [`project.cpp`](project.cpp) has `readProject()` for opening any of these three shapes and `workspaceOf()` for reading one graph with its saved view.
- [`componentLibrary.cpp`](componentLibrary.cpp) reconciles definitions with the project's library, assigns IDs on conflict, and checks whether any graph still uses a version.
- [`jsonFile.cpp`](jsonFile.cpp) shows how the reader checks the file size and parses JSON.

[Architecture walkthrough](../../../docs/architecture.md#b7-a-run-end-to-end) · [Workspace state](../../workspace/README.md)
