# Starting the desktop app

The desktop code opens the SmartFlow Sandbox window. It sets up Qt, reads the command-line options, and asks the demo setup to create an editor and its Viewer. It hands an optional file to the editor and starts the Qt event loop so the window can respond to clicks and run updates.

For example, opening `examples/number.graph.json` loads the two-node graph into the editor. After **Run pipeline**, the Viewer shows the last node's primary output, `21` from `scale`. If a graph offers image outputs, the Viewer lists them by step and port. It also offers **Pipeline output** when the last node has a non-image primary output. A component's first exposed output defines its primary output. When the editor invalidates the report, the Viewer clears old text and discards results from any pending image decode. [Viewer output selection](imageViewerWidget.cpp)

## Start reading here

- [`main.cpp`](main.cpp) creates the Qt application and hands the startup options to `launchDesktop()`.
- [`desktopApplication.cpp`](desktopApplication.cpp) shows how `launchDesktop()` creates the workspace, loads the requested file, attaches the Viewer, and shows the window.
- [`desktopOptions.cpp`](desktopOptions.cpp) shows the optional startup file, `--use` and the `SMARTFLOW_TEST_DATA_DIR` profile override.
- [`imageViewerWidget.cpp`](imageViewerWidget.cpp) shows how `attach()` subscribes to progress, completion and invalidation signals and how `refreshRun()` renders the latest report.

[Beginner architecture guide](../../../docs/architecture-for-beginners.md) · [Demo setup](../demo/README.md) · [Workspace UI](../../workspace/ui/README.md)
