# Canvas, controls, and run displays

These Qt widgets turn workspace state into the screen you see. They use the active graph and selection to draw boxes, wires, and controls. They forward clicks, wire drags, and parameter changes to the workspace. During a run they use the latest report to show step status, results, and timing.

In **Build** mode, click `scale` on the canvas. The inspector reads the selected node's algorithm descriptor to decide which controls to show, including **Factor**. When you commit a value, the inspector passes the edit to the workspace. The canvas and inspector identify wires by node and port, so extra saved endpoint fields do not change which connection is shown. Opening another document cancels unfinished wire gestures. The Gantt timeline uses the report to show when steps are ready and when they run. [Canvas](canvasWidget.cpp) · [Inspector](inspection.cpp) · [Gantt](gantt.cpp)

In **Use** mode, open the [component project](../../../examples/component.project.json) and select **Scale twice** as the tool. You get the component's exposed controls and output while the **Run pipeline** action still runs the entire active graph, including the number source feeding the tool. The [Use panel](workspaceUse.cpp) builds that view from the selected instance.

## Start reading here

- [`workspaceUi.cpp`](workspaceUi.cpp) assembles the workspace widget and routes document and run updates to the controls that display them.
- [`workspaceToolbar.cpp`](workspaceToolbar.cpp) creates the top toolbar and its File, Graph and Workflows menus. Search for `Run pipeline` to see where the button sends the click.
- [`workspaceGraphPanel.cpp`](workspaceGraphPanel.cpp) builds the canvas panel, node picker, zoom and history controls.
- [`workspaceDock.cpp`](workspaceDock.cpp) arranges the supplied panels and connects their selectors and dividers through edit callbacks.
- [`workspaceBannerWidget.cpp`](workspaceBannerWidget.cpp) displays workspace diagnostics and retains the recovery warning across run updates.
- [`workspaceViewer.cpp`](workspaceViewer.cpp) tracks the selected node and port, resolves the value from the run, and supplies a text Viewer for workspaces that use the default display.
- [`workspaceRunSettings.cpp`](workspaceRunSettings.cpp) builds the native scheduling popup, synchronizes its controls with the execution coordinator and silences them during teardown.
- [`inspection.cpp`](inspection.cpp) has `refreshInspector()` to populate controls and `refreshSelectedRun()` to display the selected step's results.

[Beginner architecture guide](../../../docs/architecture-for-beginners.html) · [Workspace state](../README.md) · [Flow execution](../../flow/execution/README.md)
