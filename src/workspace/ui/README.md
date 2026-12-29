# Canvas, controls, and run displays

These Qt widgets turn workspace state into the screen you see. They use the active graph and selection to draw boxes, wires, and controls. They forward clicks, wire drags, and parameter changes to the workspace. During a run they use the latest report to show step status, results, and timing.

In **Build** mode, click `scale` on the canvas. The inspector reads the parameters the selected node's method declares to decide which controls to show, including **Factor**. When you commit a value, the inspector passes the edit to the workspace. The canvas and inspector identify wires by node and port, so extra saved endpoint fields do not change which connection is shown. Opening another document cancels unfinished wire gestures. The Gantt timeline uses the report to show when steps are ready and when they run. [Canvas](canvasWidget.cpp) · [Inspector](workspaceInspectorPanel.cpp) · [Gantt](workspaceGanttPanel.cpp)

In **Use** mode, open the [component project](../../../examples/component.project.json) and select **Scale twice** as the tool. You get the component's exposed controls and output while the **Run pipeline** action still runs the entire active graph, including the number source feeding the tool. The [Use panel](workspaceUsePanel.cpp) builds that view from the selected instance.

## Start reading here

- [`workspaceUi.cpp`](workspaceUi.cpp) assembles the workspace widget and routes document and run updates to the controls that display them.
- [`workspaceToolbar.cpp`](workspaceToolbar.cpp) creates the top toolbar and its File, Graph and Workflows menus. Search for `runButton` to see where the button sends the click. [`toolbarControls.h`](toolbarControls.h) holds the buttons and the status text that paint themselves.
- [`workspaceFileDialogs.cpp`](workspaceFileDialogs.cpp) chooses document and component paths before dispatching file commands.
- [`workspaceGraphPanel.cpp`](workspaceGraphPanel.cpp) builds the canvas panel, node picker, zoom and history controls. [`canvasScene.cpp`](canvasScene.cpp) indexes card bounds, ports and wires for painting and hit testing.
- [`canvasScene.cpp`](canvasScene.cpp) retains card layout and port names for the current graph. The canvas draws that scene and handles pointer and keyboard gestures.
- [`workspaceDock.cpp`](workspaceDock.cpp) arranges the supplied panels and connects their selectors and dividers through edit callbacks.
- [`workspaceBannerWidget.cpp`](workspaceBannerWidget.cpp) summarizes workspace diagnostics, exposes their full text to assistive technology and keeps the recovery warning visible across run updates.
- [`workspaceViewerPanel.cpp`](workspaceViewerPanel.cpp) tracks the selected node and port, resolves the value from the run, and supplies a text Viewer for workspaces that use the default display.
- [`workspaceRunSettings.cpp`](workspaceRunSettings.cpp) builds the native scheduling popup and synchronizes its controls with the execution coordinator.
- [`workspaceInspectorPanel.cpp`](workspaceInspectorPanel.cpp) has `refreshInspector()` to populate controls and `refreshSelectedRun()` to display the selected step's results. Build and Use both create parameter controls with [`parameterForm.cpp`](parameterForm.cpp).
- [`componentDialog.cpp`](componentDialog.cpp) manages the selected steps and the exposed interface while creating a component. [`workspaceFileDialogs.cpp`](workspaceFileDialogs.cpp) routes file choices to state commands.
- [`parameterForm.cpp`](parameterForm.cpp) builds and validates the parameter fields shared by the inspector and Use panel.
- [`layoutMetrics.h`](layoutMetrics.h) names the margins, spacing and control height that panels share. [`widgetHelpers.h`](widgetHelpers.h) holds the small pieces built from them.
- [`hostSafe.h`](hostSafe.h) keeps a control until Qt is done with it when a host deletes the workspace or opens another document in answer to a choice. It also silences the choices and fields of a workspace or panel that is about to be deleted.
- [`componentDialog.cpp`](componentDialog.cpp) owns the step selection and exposed-port tables for a new component.
- [`workspaceGanttPanel.cpp`](workspaceGanttPanel.cpp) projects the run report into Gantt rows and updates those rows in place as progress arrives.

[Architecture walkthrough](../../../docs/architecture.md#b7-a-run-end-to-end) · [Workspace state](../README.md) · [Flow execution](../../flow/execution/README.md)
