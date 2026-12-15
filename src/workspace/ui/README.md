# Canvas, controls, and run displays

These Qt widgets turn workspace state into the screen you see. They use the active graph and selection to draw boxes, wires, and controls. They forward clicks, wire drags, and parameter changes to the workspace. During a run they use the latest report to show step status, results, and timing.

In **Build** mode, click `scale` on the canvas. The inspector reads the selected node's algorithm descriptor to decide which controls to show, including **Factor**. When you commit a value, the inspector passes the edit to the workspace. The [canvas](canvasWidget.cpp) draws the graph and handles gestures. The [Gantt timeline](gantt.cpp) uses the report to show when steps are ready and when they run.

In **Use** mode, open the [component project](../../../examples/component.project.json) and select **Scale twice** as the tool. You get the component's exposed controls and output while the **Run pipeline** action still runs the entire active graph, including the number source feeding the tool. The [Use panel](workspaceUse.cpp) builds that view from the selected instance.

## Start reading here

- [`workspaceLayout.cpp`](workspaceLayout.cpp) creates the header and panels. Search for `Run pipeline` to see where the button sends the click.
- [`inspection.cpp`](inspection.cpp) has `refreshInspector()` to populate controls and `refreshSelectedRun()` to display the selected step's results.
- [`workspaceUi.cpp`](workspaceUi.cpp) has `refresh()` and `refreshProgress()`. Compare how it responds to a selection change and how it updates panels during a run.

[Beginner architecture guide](../../../docs/architecture-for-beginners.md) · [Workspace state](../README.md) · [Flow execution](../../flow/execution/README.md)
