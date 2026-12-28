# Starting the desktop app

The desktop code opens the SmartFlow Sandbox window. It sets up Qt, reads the command-line options, and asks the demo setup to create a workspace widget and its Viewer. It hands an optional file to the workspace widget and starts the Qt event loop so the window can respond to clicks and run updates.

After running the number demo, select **Scale number** to see its output, `21`. Right-click the node and choose **View port → Inputs → number** to see the value coming from **Number source**, `7`. A component's first exposed output defines its primary output. The workspace selects the port and resolves its value. The desktop Viewer formats text and decodes images on a worker thread. When the workspace invalidates the report, the Viewer clears the value and discards any pending image decode. [Port selection](../../workspace/ui/workspaceViewerPanel.cpp) · [Desktop Viewer](imageViewerWidget.cpp)

## Start reading here

- [`main.cpp`](main.cpp) creates the Qt application and hands the startup options to `launchDesktop()`.
- [`desktopApplication.cpp`](desktopApplication.cpp) shows how `launchDesktop()` creates the workspace, loads the requested file, attaches the Viewer, and shows the window.
- [`desktopOptions.cpp`](desktopOptions.cpp) shows the optional startup file, `--use` and the `SMARTFLOW_TEST_DATA_DIR` profile override.
- [`desktopLogging.cpp`](desktopLogging.cpp) starts a session log in the app data folder. Builds with crash reports enabled also use `logs/crashes`. The app also starts when it cannot write there.
- [`imageViewerWidget.cpp`](imageViewerWidget.cpp) shows how `displayNodePort()` renders the selected port and how `attach()` connects the image input controls to the workspace.

[Architecture walkthrough](../../../docs/architecture.md#b7-a-run-end-to-end) · [Demo setup](../demo/README.md) · [Workspace UI](../../workspace/ui/README.md)
