# Starting the desktop app

The desktop code opens the SmartFlow Sandbox window. It sets up Qt, reads the command-line options, and asks the demo setup to create an editor and its Viewer. It hands an optional file to the editor and starts the Qt event loop so the window can respond to clicks and run updates.

For example, opening `examples/number.graph.json` loads the two-node graph into the editor. After you click **Run pipeline**, the Viewer hears about new reports from the editor. For this numeric graph it displays the primary output of the last node listed in the graph, `scale`, which is `21`. For an image graph it can show the image from the output you select.

## Start reading here

- [`main.cpp`](main.cpp) creates the Qt application and hands the startup options to `launchDesktop()`.
- [`desktopApplication.cpp`](desktopApplication.cpp) shows how `launchDesktop()` creates the workspace, loads the requested file, attaches the Viewer, and shows the window.
- [`imageViewerWidget.cpp`](imageViewerWidget.cpp) shows how `attach()` subscribes to editor signals and `refreshRun()` turns the latest run report into a display.

[Beginner architecture guide](../../../docs/architecture-for-beginners.md) · [Demo setup](../demo/README.md) · [Workspace UI](../../workspace/ui/README.md)
