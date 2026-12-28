# Codebase review: architecture, clean code, UI design system and naming

Status: everything is done except the points below. The text describes the code as it was at the time of the review. All line references are to commit `4f7095d`, so names and lines in the finished parts are the old ones. Links to a renamed file open the new one. The light values of `statusSkipped` and `statusDone` in section 3 are the old ones too.

Still open, on purpose:

- **C5, B5 and the ID limit in `componentStorage.cpp`:** the owner decided to leave the storage code as it is. The renames `detail::identifier` and `ComponentLibrary::fromGraph` in group 5 belong to that code too.
- **`workspaceHelpers.*` to `documentIds.*` in group 5, `state` in group 4, and C8 in `workspaceLog.cpp`:** they touch the Log, which `607dc0d` changed at the same time.
- **The table of the Log is not a `HostSafe` control:** a host that deletes the workspace in answer to a double-click on a Log row can crash the app. Use `deleteLater()` until the other branch is merged.
- **Breaking renames:** not recommended, see group 5.

I read `src/`, `include/smartflow/`, `python/smartflow/`, `examples/` and the build files in full. I read the tests for structure and `tools/` briefly. Nothing was built, run or measured, so anything about the running app is marked "not verified".

## 1. Verdict

- **The architecture is good. No large refactoring is justified.** The layers are clear and checked by a script. The document, the run and the saved files each have one owner.
- **The earlier plan worked.** Of its 16 items, 10 are done and 6 have small leftovers. The run scheduler, workers, history, recovery and build files need no change.
- **The weak area is the UI layer.** Spacing and sizes are typed in by hand, the same small pieces are built several times, and class names follow no single pattern.
- **The UI also bypasses helpers that already exist**, for the selected node and for card geometry.
- **The rest is small:** one pair of boolean flags, a few repeated limits, five long functions and one very long test file.
- **Two new bugs deserve attention:** a cancelled step is drawn in the color that means "worked", and a mistyped `exclusive` setting in a step registration is ignored without a message.

Recommended: do C1 to C5, fix the two bugs, then stop and see whether the rest still bothers you.

## 2. Findings by priority

Size: S is one small commit. M is several commits or many files. Every change below is internal and can land alone, after the items it needs.

| ID | Finding | Size | Risk | Needs |
| --- | --- | --- | --- | --- |
| **Do first** | | | | |
| C1 | Layout values and small panel pieces have no shared definition | M | Low | None |
| C2 | Painting a card repeats the card's geometry | S | Low | None |
| C3 | The selected node and view keys are read by hand in nine files | S | Low | None |
| C4 | Six panel classes take the public host widget and need only a `QWidget&` | M | Low | None |
| C5 | The `ComponentLibrary` class is not in the file with its name | M | Low | None |
| **Do next** | | | | |
| C6 | `acceptWorkspace` still takes two flags, and one combination makes no sense | S | Low | None |
| C7 | Panel classes and their members are named inconsistently | M | Low | After C4 |
| C8 | Run status and phase are compared as text in five files | S | Low | None |
| C9 | The thread limit and the ID length are written out in many places | S | Low | None |
| C10 | The three sections of a component's interface are spelled out in five places | S | Low | None |
| C11 | Five functions are too long to follow in one reading | M | Medium | After C1, C4 |
| C12 | `tests/core.cpp` is one 2,812-line file with two very long tests | M | Low | None |
| **Optional** | | | | |
| C13 | The same thing has different names on different screens | S | Low | Decision 3 |
| C14 | Small cleanups | S | Low | None |

### Do first

#### C1. Layout values and small panel pieces have no shared definition

**Where:** the full list is in [section 3](#3-ui-constants). The repeated pieces are:

| Piece | Built separately in |
| --- | --- |
| Panel header (title in bold, buttons on the right) | [workspaceDock.cpp:119-127](../../src/workspace/ui/workspaceDock.cpp#L119-L127), [workspaceUse.cpp:39-46](../../src/workspace/ui/workspaceUsePanel.cpp#L39-L46), [workspaceLogWidget.cpp:123-127](../../src/workspace/ui/workspaceLogWidget.cpp#L123-L127) |
| Empty-state text | [gantt.cpp:156-158](../../src/workspace/ui/workspaceGanttPanel.cpp#L156-L158), [inspection.cpp:117](../../src/workspace/ui/workspaceInspectorPanel.cpp#L117), [workspaceUse.cpp:47-52](../../src/workspace/ui/workspaceUsePanel.cpp#L47-L52) |
| Hidden bold error label | [componentDialog.cpp:136-142](../../src/workspace/ui/componentDialog.cpp#L136-L142), [workspaceUse.cpp:95-101](../../src/workspace/ui/workspaceUsePanel.cpp#L95-L101), [parameterForm.cpp:143-146](../../src/workspace/ui/parameterForm.cpp#L143-L146) |
| Issue list: short text, full tooltip, accessible description | [workspaceBannerWidget.cpp:41-58](../../src/workspace/ui/workspaceBannerWidget.cpp#L41-L58), [workspaceUse.cpp:275-279](../../src/workspace/ui/workspaceUsePanel.cpp#L275-L279) |
| Plain-text label, although `plainLabel` exists | [inspection.cpp:146-147](../../src/workspace/ui/workspaceInspectorPanel.cpp#L146-L147), [workspaceUse.cpp:82-85](../../src/workspace/ui/workspaceUsePanel.cpp#L82-L85), [workspaceUse.cpp:90-93](../../src/workspace/ui/workspaceUsePanel.cpp#L90-L93) |

**Problem:** three headers use three different margins, and two of the three empty texts do not wrap. The parameter error label does not wrap, although the other two error labels do.

**Cost today:** each new panel copies whichever neighbor was opened first, so the differences grow. The control height 32 is typed in six places.

**Change:** add named values and three helpers next to the existing ones in [widgetHelpers.h](../../src/workspace/ui/widgetHelpers.h):

```cpp
QLabel* emptyState(const QString& text);                     // plain, wrapped, top-aligned
QLabel* issueLabel();                                        // plain, wrapped, bold, hidden
void showIssues(QLabel& label, const QString& summary, const QString& full);
```

Land it in two steps: first name the values without moving a pixel, then settle the differences while looking at the app. Do not build a theme class. Native Qt and palette roles already cover the rest.

#### C2. Painting a card repeats the card's geometry

**Where:** [canvasWidget.cpp:240-250](../../src/workspace/ui/canvasWidget.cpp#L240-L250), [canvasWidget.cpp:259-261](../../src/workspace/ui/canvasWidget.cpp#L259-L261), against [cardGeometry.h:10-13](../../src/workspace/cardGeometry.h#L10-L13).

**Problem:** `paintCards` uses 47, 168, 10, 21 and 18. Of these, 47 is `headerHeight - 1` and 168 is `width - 2 * 10`. The header and the ports are drawn from different sources.

**Cost today:** changing `card::width` or `card::headerHeight` moves the ports and the hit areas but not the text, the header fill or the line under it.

**Change:**

```cpp
// cardGeometry.h
inline constexpr double textInset{10};
inline constexpr double textWidth{width - 2 * textInset};
inline constexpr double titleRowHeight{21};
inline constexpr double subtitleRowHeight{18};
```

Leave `portReachInside{47}` in [canvasScene.cpp:11](../../src/workspace/ui/canvasScene.cpp#L11) alone. It is a click distance that happens to have the same value.

#### C3. The selected node and view keys are read by hand

**Where:** twelve reads of `projectState.workspace().value("selection").toString()`: [componentDialog.cpp:88](../../src/workspace/ui/componentDialog.cpp#L88), [gantt.cpp:213](../../src/workspace/ui/workspaceGanttPanel.cpp#L213), [inspection.cpp:89](../../src/workspace/ui/workspaceInspectorPanel.cpp#L89), [inspection.cpp:306](../../src/workspace/ui/workspaceInspectorPanel.cpp#L306), [workspaceComponents.cpp:31](../../src/workspace/ui/workspaceComponentsMenu.cpp#L31), [workspaceComponents.cpp:37](../../src/workspace/ui/workspaceComponentsMenu.cpp#L37), [workspaceComponents.cpp:43](../../src/workspace/ui/workspaceComponentsMenu.cpp#L43), [workspaceComponents.cpp:67](../../src/workspace/ui/workspaceComponentsMenu.cpp#L67), [workspaceComponents.cpp:96](../../src/workspace/ui/workspaceComponentsMenu.cpp#L96), [workspaceLogWidget.cpp:328](../../src/workspace/ui/workspaceLogWidget.cpp#L328), [workspaceUi.cpp:196](../../src/workspace/ui/workspaceUi.cpp#L196), [workspaceComponentCommands.cpp:291](../../src/workspace/workspaceComponentCommands.cpp#L291). Other raw keys: [canvasScene.cpp:26](../../src/workspace/ui/canvasScene.cpp#L26), [workspaceGraphPanel.cpp:93](../../src/workspace/ui/workspaceGraphPanel.cpp#L93), [workspaceUi.cpp:109](../../src/workspace/ui/workspaceUi.cpp#L109), [workspaceComponentCommands.cpp:129](../../src/workspace/workspaceComponentCommands.cpp#L129), [workspaceComponentCommands.cpp:143-144](../../src/workspace/workspaceComponentCommands.cpp#L143-L144), [workspaceComponentCommands.cpp:290](../../src/workspace/workspaceComponentCommands.cpp#L290).

**Problem:** `workspace_view::selection()` and `positions()` exist ([workspaceView.h:9-17](../../src/workspace/workspaceView.h#L9-L17)) and [the style guide](../coding-style.md) asks for them. Most of the UI does not use them.

**Cost today:** a typo in a key compiles and reads as "nothing selected". The long expression also hides what the code is asking.

**Change:** add `QString WorkspaceState::selectedNode() const`, use it for the reads, and use the `view_keys` constants for the rest. No behavior changes.

#### C4. Six panel classes take the public host widget

**Where:** [gantt.h:52](../../src/workspace/ui/workspaceGanttPanel.h#L52), [inspection.h:56](../../src/workspace/ui/workspaceInspectorPanel.h#L56), [workspaceComponents.h:33](../../src/workspace/ui/workspaceComponentsMenu.h#L33), [workspaceGraphPanel.h:39](../../src/workspace/ui/workspaceGraphPanel.h#L39), [workspaceToolbar.h:49](../../src/workspace/ui/workspaceToolbar.h#L49), [workspaceUse.h:48](../../src/workspace/ui/workspaceUsePanel.h#L48).

**Problem:** each stores `WorkflowWorkspaceWidget&`, the class that hosts use. I checked every use. Almost all of them need only a `QWidget`: a signal context, a guard for lifetime or a dialog parent. The rest are nine calls that the public class passes straight back to the state the panel already holds:

| Call | Where | What it forwards to |
| --- | --- | --- |
| `undo()`, `redo()` | [workspaceGraphPanel.cpp:40-41](../../src/workspace/ui/workspaceGraphPanel.cpp#L40-L41), [workspaceUse.cpp:106-108](../../src/workspace/ui/workspaceUsePanel.cpp#L106-L108) | `editing.travel(…)` |
| `start()`, `cancel()` | [workspaceToolbar.cpp:161-163](../../src/workspace/ui/workspaceToolbar.cpp#L161-L163) | `execution.start()`, `execution.cancelRun()` |
| `setUseMode(bool)` | [workspaceToolbar.cpp:199](../../src/workspace/ui/workspaceToolbar.cpp#L199) | `editing.setUseMode()` or `setBuildMode()` |
| `removeComponentVersion()` | [workspaceComponents.cpp:118](../../src/workspace/ui/workspaceComponentsMenu.cpp#L118), [workspaceComponents.cpp:124](../../src/workspace/ui/workspaceComponentsMenu.cpp#L124) | `componentCommands.removeComponent()` |

**Cost today:** panels depend on the class that contains them, so it is unclear which path an action takes, and a change to the public class recompiles every panel.

**Change:** take `QWidget&`, as `WorkspaceDock`, `WorkspaceRunSettings` and `WorkspaceFileDialogs` already do, and call the state directly:

```cpp
WorkspaceGraphPanel(WorkspaceState& workspaceState, QWidget& workspaceWidget);
undoButton = button(tools, "Undo", [this] { workspaceState.editing.travel(WorkspaceHistory::Direction::Undo); });
```

Keep every `QPointer` guard, as `QPointer<QWidget>`. The public `setUseMode` ignores a call that changes nothing ([workflowWorkspaceWidget.cpp:164-173](../../src/workspace/ui/workflowWorkspaceWidget.cpp#L164-L173)). Move that check into `WorkspaceEditing::setUseMode(bool on)` so both paths keep it.

#### C5. `ComponentLibrary` is not in the file with its name

**Where:** the class is in [componentStorage.cpp:76](../../src/flow/componentStorage.cpp#L76). The files named `persistence/componentLibrary.{h,cpp}` hold two functions about projects and no such class ([componentLibrary.h:7-9](../../src/flow/persistence/componentLibrary.h#L7-L9)). `componentStorageInternal.h` declares functions defined in `componentStorage.cpp`.

**Problem:** searching by name leads to the wrong file. A header without its own `.cpp` also breaks the matching-header rule in [the style guide](../coding-style.md). At 499 lines, `componentStorage.cpp` mixes portable graph files with library reconciliation.

**Change:** two commits.

1. Rename `persistence/componentLibrary.*` to `persistence/projectComponents.*`.
2. Move the class and the three functions of `componentStorageInternal.h` to a new `src/flow/componentLibrary.{h,cpp}`, and delete that header. `componentStorage.*` keeps the public `graphForFile` and `graphFromFile`.

### Do next

#### C6. Two flags in `acceptWorkspace`

**Where:** [workspaceEditing.h:59-60](../../src/workspace/workspaceEditing.h#L59-L60), [workspaceEditing.cpp:299-320](../../src/workspace/workspaceEditing.cpp#L299-L320). Calls such as `acceptWorkspace(next, true, true, …)` are at [workspaceEditing.cpp:41](../../src/workspace/workspaceEditing.cpp#L41), [workspaceEditing.cpp:71](../../src/workspace/workspaceEditing.cpp#L71), [workspaceEditing.cpp:99](../../src/workspace/workspaceEditing.cpp#L99) and [workspaceEditing.cpp:117](../../src/workspace/workspaceEditing.cpp#L117).

**Problem:** two booleans allow four cases, but only three are used. "Loading without history" never happens. The reader has to look up what `true, true` means.

**Change:** `enum class Change { Unrecorded, GraphEdit, Load };` in place of both flags, and the same value in the private `apply`. This finishes R12.

#### C7. Panel classes and their members are named inconsistently

`WorkspaceGraphPanel` says what it is. `WorkspaceUse`, `WorkspaceInspection` and `WorkspaceViewer` do not. `pipelineGraphPanel`, `stepInspectorPanel` and `executionGanttPanel` are members whose names do not match their classes ([workspaceUi.h:45-52](../../src/workspace/ui/workspaceUi.h#L45-L52)). Renames are in [section 4](#4-renames).

#### C8. Run status and phase are compared as text

**Where:** 18 comparisons outside the runner: [canvasWidget.cpp:61-63](../../src/workspace/ui/canvasWidget.cpp#L61-L63), [gantt.cpp:80](../../src/workspace/ui/workspaceGanttPanel.cpp#L80), [gantt.cpp:127](../../src/workspace/ui/workspaceGanttPanel.cpp#L127), [workspaceUse.cpp:310-313](../../src/workspace/ui/workspaceUsePanel.cpp#L310-L313), [workspaceViewer.cpp:48](../../src/workspace/ui/workspaceViewerPanel.cpp#L48), [workspaceLog.cpp:243-244](../../src/workspace/workspaceLog.cpp#L243-L244), [workspaceLog.cpp:268-273](../../src/workspace/workspaceLog.cpp#L268-L273), [workspaceLog.cpp:322-324](../../src/workspace/workspaceLog.cpp#L322-L324).

**Problem:** `StepStatus` and its text conversion exist, but in a private runner header ([runnerReport.h:16-29](../../src/flow/execution/runnerReport.h#L16-L29)). The run phase has no type at all ([runnerReport.cpp:190](../../src/flow/execution/runnerReport.cpp#L190), [runnerReport.cpp:309](../../src/flow/execution/runnerReport.cpp#L309)).

**Cost today:** low, because the set of values is stable. Still, a `switch` over the type would have made the cancelled color (N1) a deliberate choice.

**Change:** move `StepStatus` to a small `src/flow/execution/runStatus.h`, add `RunPhase` beside it, and add that header to `PRIVATE_WORKSPACE_INCLUDES` in [check_boundaries.py:26-30](../../tools/check_boundaries.py#L26-L30). The report keeps its text values, which are a public format.

#### C9. Limits written out in many places

| Limit | Repeated in | One home |
| --- | --- | --- |
| 64 threads | [runScheduler.cpp:7](../../src/flow/execution/runScheduler.cpp#L7), [workspaceExecution.cpp:41](../../src/workspace/workspaceExecution.cpp#L41), [workspaceRunSettings.cpp:103-105](../../src/workspace/ui/workspaceRunSettings.cpp#L103-L105), [workspaceRunSettings.cpp:152](../../src/workspace/ui/workspaceRunSettings.cpp#L152), [runnerRequest.cpp:64-66](../../src/app/runner/runnerRequest.cpp#L64-L66) | `runThreadLimit` in `runner.h`, beside [runner.h:26](../../src/flow/execution/runner.h#L26) |
| 80 characters in an ID | [internal.cpp:17](../../src/flow/internal.cpp#L17), [graphFlattening.cpp:64](../../src/flow/graphFlattening.cpp#L64), [component.cpp:249](../../src/flow/component.cpp#L249), [componentStorage.cpp:191](../../src/flow/componentStorage.cpp#L191), [workspaceHelpers.cpp:28](../../src/workspace/workspaceHelpers.cpp#L28), [componentDefinition.cpp:66](../../src/flow/componentDefinition.cpp#L66) | `graphIdLimit` in [graphData.h:8](../../src/flow/graphData.h#L8) |

64 is also the node limit and the graph limit, so a search for the number finds three different rules. Both constants would be additions to public headers, which breaks no host. The Python SDK keeps its own check ([python/smartflow/__init__.py:60-62](../../python/smartflow/__init__.py#L60-L62)).

#### C10. Component interface sections spelled out in five places

**Where:** `"inputs"`, `"outputs"`, `"controls"` with `"param"` or `"port"`: [component.cpp:239-241](../../src/flow/component.cpp#L239-L241), [component.cpp:281-283](../../src/flow/component.cpp#L281-L283), [componentDefinition.cpp:49-54](../../src/flow/componentDefinition.cpp#L49-L54), [validation.cpp:132-140](../../src/flow/validation.cpp#L132-L140), [componentDialog.h:60-62](../../src/workspace/ui/componentDialog.h#L60-L62). The helper `target()` is also written twice: [component.cpp:30-38](../../src/flow/component.cpp#L30-L38), [componentDefinition.cpp:28-36](../../src/flow/componentDefinition.cpp#L28-L36).

**Change:** one internal list in `componentDefinition.h`, used by the four Flow places. Keep one `target()` there. The dialog keeps its own list because it also holds the visible titles.

#### C11. Long functions

| Function | Lines | Natural split |
| --- | --- | --- |
| `flattenGraph` [graphFlattening.cpp:12](../../src/flow/graphFlattening.cpp#L12) | 117 | Add the steps of one instance; reconnect outer edges (rest of R13) |
| `WorkspaceToolbar::build` [workspaceToolbar.cpp:66](../../src/workspace/ui/workspaceToolbar.cpp#L66) | 104 | Logo and name; graph menu; run controls |
| `WorkspaceUse::refreshUse` [workspaceUse.cpp:185](../../src/workspace/ui/workspaceUsePanel.cpp#L185) | 93 | Tool list; parameter form; output list; issues |
| `WorkspaceUse::build` [workspaceUse.cpp:30](../../src/workspace/ui/workspaceUsePanel.cpp#L30) | 83 | Shrinks on its own with C1 |
| `CanvasWidget::contextMenuEvent` [canvasWidget.cpp:532](../../src/workspace/ui/canvasWidget.cpp#L532) | 83 | Build the menu; carry out the choice |

In `contextMenuEvent`, keep every check after `menu->exec()`. They handle a host that changes the document or deletes the widget while the menu is open. That is why this item has medium risk.

#### C12. `tests/core.cpp`

**Problem:** `scheduling()` (`core.cpp:1235`) has 591 lines and `components()` (`core.cpp:2263`) has 464. The first failed check throws, so it hides every later result. The message gives a line but no file (`core.cpp:29-36`).

**Change:** split by area into `tests/core/`, as `tests/workspace/` already is: graph, project, registry, plan and cache, scheduling, components. Keep the `core` target and test name so that the documented commands still work. Add the file name to `checkAt` first, and break up the two long functions while moving them. Moving to Qt Test would also report every failure, but it is not needed for the split.

### Optional

#### C13. One word per thing on screen

| Today | Where | Proposed |
| --- | --- | --- |
| "Select a step to inspect it." and "Select a node to view its ports." | [inspection.cpp:117](../../src/workspace/ui/workspaceInspectorPanel.cpp#L117), [workspaceViewer.cpp:107](../../src/workspace/ui/workspaceViewerPanel.cpp#L107) | "node" in both |
| "The graph already has 64 steps." | [workspaceEditing.cpp:410](../../src/workspace/workspaceEditing.cpp#L410) | "nodes" |
| "Run the graph to measure…" beside **Run pipeline** | [gantt.cpp:156](../../src/workspace/ui/workspaceGanttPanel.cpp#L156) | "Run the pipeline to measure…" |
| **Export diagnostics…** opens "Export run diagnostics" | [workspaceToolbar.cpp:182](../../src/workspace/ui/workspaceToolbar.cpp#L182), [workspaceFileDialogs.cpp:58](../../src/workspace/ui/workspaceFileDialogs.cpp#L58) | Same words in the menu and the dialog |

No test checks these texts. The guide quotes the second one ([architecture.md:310](../../docs/architecture.md#L310)). "Run the pipeline to view its output" is written in three files ([workspaceUse.cpp:318](../../src/workspace/ui/workspaceUsePanel.cpp#L318), [workspaceViewer.cpp:37](../../src/workspace/ui/workspaceViewerPanel.cpp#L37), [imageViewerWidget.cpp:26](../../src/app/desktop/imageViewerWidget.cpp#L26)). Share the first two only: the image Viewer is host code and uses public headers.

#### C14. Small cleanups

- Remove the comment about placing cards. Its function moved to `cardGeometry.h` ([workspaceHelpers.h:10](../../src/workspace/workspaceHelpers.h#L10)).
- Use `graph_edits::replaceNode` instead of the loop at [workspaceComponentCommands.cpp:283-288](../../src/workspace/workspaceComponentCommands.cpp#L283-L288).
- Rename the parameter instead of making an alias: [workspaceComponentCommands.cpp:158](../../src/workspace/workspaceComponentCommands.cpp#L158), [workspaceComponentCommands.cpp:297](../../src/workspace/workspaceComponentCommands.cpp#L297).
- Give `CanvasWidget` a `@brief`, and replace its public `reports` and `viewTools` with setters ([canvasWidget.h:27](../../src/workspace/ui/canvasWidget.h#L27), [canvasWidget.h:32](../../src/workspace/ui/canvasWidget.h#L32)). `setReports` can then also repaint.
- Use the `Direction` type in `travelFromKeyboard(bool back)` ([inspection.h:35](../../src/workspace/ui/workspaceInspectorPanel.h#L35)).

### What it costs to add something

| Addition | Files to change | Avoidable? |
| --- | --- | --- |
| Step type | One registration in the host. No UI, file or runner change | Already ideal |
| File format | `WorkspaceFiles`, `WorkspaceFileDialogs`, one menu entry in `WorkspaceToolbar` | No, and it is small |
| Panel | Key and default order ([projectView.h:15-18](../../src/flow/persistence/projectView.h#L15-L18), [workspaceData.cpp:42-43](../../src/flow/persistence/workspaceData.cpp#L42-L43)), titles, contents and order in the dock ([workspaceDock.cpp:94-97](../../src/workspace/ui/workspaceDock.cpp#L94-L97), [workspaceDock.cpp:109-112](../../src/workspace/ui/workspaceDock.cpp#L109-L112), [workspaceDock.cpp:259-260](../../src/workspace/ui/workspaceDock.cpp#L259-L260)), its `Panels` struct ([workspaceDock.h:24-30](../../src/workspace/ui/workspaceDock.h#L24-L30)), and `WorkspaceUi` | Partly. One list of key, title and widget would do, but the dock has four fixed places ([workspaceDock.cpp:211-214](../../src/workspace/ui/workspaceDock.cpp#L211-L214)). Wait until a fifth panel is planned |

## 3. UI constants

Proposed in a new `src/workspace/ui/layoutMetrics.h`. The first group keeps every pixel. The second changes how the app looks, so check it on screen.

**Values that already agree**

| Name | Value | Meaning | Used today in |
| --- | --- | --- | --- |
| `tightSpacing` | 4 | Tools that belong together | [workspaceGraphPanel.cpp:58-59](../../src/workspace/ui/workspaceGraphPanel.cpp#L58-L59), [workspaceToolbar.cpp:71-72](../../src/workspace/ui/workspaceToolbar.cpp#L71-L72) |
| `controlSpacing` | 6 | Controls in one row or column | [widgetHelpers.h:41](../../src/workspace/ui/widgetHelpers.h#L41), [componentDialog.cpp:27](../../src/workspace/ui/componentDialog.cpp#L27), [inspection.cpp:114](../../src/workspace/ui/workspaceInspectorPanel.cpp#L114), [workspaceUse.cpp:62](../../src/workspace/ui/workspaceUsePanel.cpp#L62), [workspaceUse.cpp:104](../../src/workspace/ui/workspaceUsePanel.cpp#L104), [workspaceUse.cpp:228](../../src/workspace/ui/workspaceUsePanel.cpp#L228), [workspaceLogWidget.cpp:135](../../src/workspace/ui/workspaceLogWidget.cpp#L135), [workspaceLogWidget.cpp:139](../../src/workspace/ui/workspaceLogWidget.cpp#L139) |
| `sectionSpacing` | 8 | Panel edges and gaps between groups | [widgetHelpers.h:40](../../src/workspace/ui/widgetHelpers.h#L40), [workspaceUi.cpp:43-44](../../src/workspace/ui/workspaceUi.cpp#L43-L44), [workspaceViewer.cpp:68](../../src/workspace/ui/workspaceViewerPanel.cpp#L68), [workspaceBannerWidget.cpp:17](../../src/workspace/ui/workspaceBannerWidget.cpp#L17), [workspaceToolbar.cpp:98](../../src/workspace/ui/workspaceToolbar.cpp#L98), [workspaceToolbar.cpp:141](../../src/workspace/ui/workspaceToolbar.cpp#L141), [workspaceToolbar.cpp:150](../../src/workspace/ui/workspaceToolbar.cpp#L150), [workspaceUse.cpp:80](../../src/workspace/ui/workspaceUsePanel.cpp#L80), [workspaceUse.cpp:102](../../src/workspace/ui/workspaceUsePanel.cpp#L102), [canvasWidget.cpp:96](../../src/workspace/ui/canvasWidget.cpp#L96) |
| `popupMargin` | 16 | Edge of a popup | [workspaceRunSettings.cpp:84](../../src/workspace/ui/workspaceRunSettings.cpp#L84) |
| `panelGap` | 7 | Between panels, and the width of a divider | [workspaceUi.cpp:51](../../src/workspace/ui/workspaceUi.cpp#L51), [workspaceUi.cpp:57](../../src/workspace/ui/workspaceUi.cpp#L57), [workspaceDock.cpp:207](../../src/workspace/ui/workspaceDock.cpp#L207) |
| `controlHeight` | 32 | Toolbar and run settings | [workspaceToolbar.cpp:46](../../src/workspace/ui/workspaceToolbar.cpp#L46), [workspaceToolbar.cpp:171](../../src/workspace/ui/workspaceToolbar.cpp#L171), [workspaceRunSettings.cpp:80](../../src/workspace/ui/workspaceRunSettings.cpp#L80), [workspaceRunSettings.cpp:94](../../src/workspace/ui/workspaceRunSettings.cpp#L94), [workspaceRunSettings.cpp:107](../../src/workspace/ui/workspaceRunSettings.cpp#L107), [workspaceRunSettings.cpp:114](../../src/workspace/ui/workspaceRunSettings.cpp#L114) |

**Values that need a decision on screen**

| Today | Where | Proposed |
| --- | --- | --- |
| Header margins (10,3,6,3), (10,7,6,7), (8,4,6,0) | [workspaceDock.cpp:122](../../src/workspace/ui/workspaceDock.cpp#L122), [workspaceUse.cpp:42](../../src/workspace/ui/workspaceUsePanel.cpp#L42), [workspaceLogWidget.cpp:124](../../src/workspace/ui/workspaceLogWidget.cpp#L124) | One: 8 at the sides, 4 above and below |
| Use page (14,12,14,12) and its empty text 14 | [workspaceUse.cpp:61](../../src/workspace/ui/workspaceUsePanel.cpp#L61), [workspaceUse.cpp:51](../../src/workspace/ui/workspaceUsePanel.cpp#L51) | `popupMargin`, renamed `pageMargin` |
| Result and control rows (0,6,0,6), (0,6,0,8) | [workspaceUse.cpp:88](../../src/workspace/ui/workspaceUsePanel.cpp#L88), [workspaceUse.cpp:229](../../src/workspace/ui/workspaceUsePanel.cpp#L229) | `controlSpacing` above and below |
| Run settings spacing 12 | [workspaceRunSettings.cpp:85-86](../../src/workspace/ui/workspaceRunSettings.cpp#L85-L86) | `sectionSpacing` |
| Timeline columns of 100 or 160, 96, 78 and 82 pixels | [gantt.cpp:230-234](../../src/workspace/ui/workspaceGanttPanel.cpp#L230-L234) | Measure the text, as the log does ([workspaceLogWidget.cpp:180-184](../../src/workspace/ui/workspaceLogWidget.cpp#L180-L184)) |
| Image Viewer edge (10,8,10,8), spacing 6 | [imageViewerWidget.cpp:64-65](../../src/app/desktop/imageViewerWidget.cpp#L64-L65), [imageViewerWidget.cpp:101](../../src/app/desktop/imageViewerWidget.cpp#L101) | 8 and 6, typed there. This is host code and should not include a private header |

**Values used once. Leave them where they are**

| Value | Where |
| --- | --- |
| Graph button 144 to 280, text padding 36 | [workspaceToolbar.cpp:33](../../src/workspace/ui/workspaceToolbar.cpp#L33), [workspaceToolbar.cpp:40](../../src/workspace/ui/workspaceToolbar.cpp#L40), [workspaceToolbar.cpp:113-114](../../src/workspace/ui/workspaceToolbar.cpp#L113-L114) |
| Status text at most 200, run button at least 108 | [workspaceToolbar.cpp:146](../../src/workspace/ui/workspaceToolbar.cpp#L146), [workspaceToolbar.cpp:167](../../src/workspace/ui/workspaceToolbar.cpp#L167) |
| Panel selector at least 84 and 14 characters | [workspaceDock.cpp:130-131](../../src/workspace/ui/workspaceDock.cpp#L130-L131) |
| Use panel at least 300 | [workspaceUse.cpp:35](../../src/workspace/ui/workspaceUsePanel.cpp#L35) |
| Component dialog 660 × 620, main window 1080 × 720 | [componentDialog.cpp:25](../../src/workspace/ui/componentDialog.cpp#L25), [desktopOptions.h:20](../../src/app/desktop/desktopOptions.h#L20) |
| Log row padding 6, column padding 18 | [workspaceLogWidget.cpp:178-184](../../src/workspace/ui/workspaceLogWidget.cpp#L178-L184) |
| Log run filter 16 characters, step chooser 6 | [workspaceLogWidget.cpp:154](../../src/workspace/ui/workspaceLogWidget.cpp#L154), [workspaceGraphPanel.cpp:31](../../src/workspace/ui/workspaceGraphPanel.cpp#L31) |
| Logo drawn at 32, shown at 24 | [workspaceToolbar.cpp:75-92](../../src/workspace/ui/workspaceToolbar.cpp#L75-L92) |
| Canvas: grid strength .35, outline .55, card corner 4 | [canvasWidget.cpp:200](../../src/workspace/ui/canvasWidget.cpp#L200), [canvasWidget.cpp:229](../../src/workspace/ui/canvasWidget.cpp#L229), [canvasWidget.cpp:239](../../src/workspace/ui/canvasWidget.cpp#L239) |
| Canvas: port circles 4 and 2, focus circle 8 | [canvasWidget.cpp:264-268](../../src/workspace/ui/canvasWidget.cpp#L264-L268), [canvasWidget.cpp:288](../../src/workspace/ui/canvasWidget.cpp#L288) |
| Divider grip strength .65, timeline bar inset 4 and 6 | [workspaceDock.cpp:67](../../src/workspace/ui/workspaceDock.cpp#L67), [gantt.cpp:74](../../src/workspace/ui/workspaceGanttPanel.cpp#L74) |

Icon sizes are never set, so they follow the platform style. Margins of 0 need no name.

**Type.** Two text styles are enough and already exist: normal, and `emphasize` for headings and problems. No font size is fixed, which is right. The canvas sets the same weight by hand ([canvasWidget.cpp:221-222](../../src/workspace/ui/canvasWidget.cpp#L221-L222)) because it paints; that is fine.

**Color.** Palette roles cover surfaces, text, focus and selection in both themes. The only fixed colors are:

| Proposed name | Light card | Dark card | Where |
| --- | --- | --- | --- |
| `statusFailed` | `#641908` | `#f08e78` | [canvasWidget.cpp:62](../../src/workspace/ui/canvasWidget.cpp#L62) |
| `statusSkipped` | `#2b3338` | `#73818b` | [canvasWidget.cpp:64](../../src/workspace/ui/canvasWidget.cpp#L64) |
| `statusDone` | `#103a27` | `#85d5ae` | [canvasWidget.cpp:65](../../src/workspace/ui/canvasWidget.cpp#L65) |
| Logo, stays local | `#8be1e6`, `#173943` | Same | [workspaceToolbar.cpp:81-86](../../src/workspace/ui/workspaceToolbar.cpp#L81-L86) |

There is one user of the status colors, so name them where they are. Tests check them in both themes ([runs.cpp:1283-1294](../../tests/workspace/runs.cpp#L1283-L1294)). I did not look at the app in either theme.

## 4. Renames

All of these are internal. Each group is one commit, and needs matching edits in `CMakeLists.txt`, the component READMEs, and the tables in [architecture.md:399-417](../../docs/architecture.md#L399-L417) and [architecture.md:997-1003](../../docs/architecture.md#L997-L1003). The architecture PDF lists the same class and file names, so groups 1 and 2 and C5 also need a PDF refresh. Do them close together and refresh it once. Counts are occurrences in `src` and `include`, then in tests.

**Group 1. Panels, after C4**

| Current | Proposed | Kind | Uses | Reason |
| --- | --- | --- | --- | --- |
| `WorkspaceInspection`, `inspection.*` | `WorkspaceInspectorPanel`, `workspaceInspectorPanel.*` | Class, files | 21 / 0 | The app and guide say "inspector"; the file name does not match its neighbors |
| `WorkspaceUse`, `workspaceUse.*` | `WorkspaceUsePanel`, `workspaceUsePanel.*` | Class, files | 13 / 0 | "Use" reads as a verb |
| `WorkspaceViewer`, `workspaceViewer.*` | `WorkspaceViewerPanel`, `workspaceViewerPanel.*` | Class, files | 12 / 0, one test include | Easy to confuse with the host's Viewer widget that it contains |
| `WorkspaceComponents`, `workspaceComponents.*` | `WorkspaceComponentsMenu`, `workspaceComponentsMenu.*` | Class, files | 14 / 0 | It is a menu; `WorkspaceComponentCommands` does the work |
| `pipelineGraphPanel` | `graphPanel` | Member | 9 / 0 | Match the class |
| `stepInspectorPanel` | `inspectorPanel` | Member | 11 / 0 | Match the class |

**Group 2. Gantt**

"Gantt" is fixed by the saved key `"gantt"`, the object name `ganttRows`, the panel title, the README and the guide. Use it for the panel. Keep "timeline" only for the column with the bars, so `TimelineDelegate` and `timelineZoom` stay.

| Current | Proposed | Kind | Uses | Reason |
| --- | --- | --- | --- | --- |
| `WorkspaceGantt`, `gantt.*` | `WorkspaceGanttPanel`, `workspaceGanttPanel.*` | Class, files | 11 / 0, two test includes | Same pattern as group 1 |
| `executionGanttPanel` | `ganttPanel` | Member | 6 / 0 | Match the class |
| `TimelineRow`, `timelineRows()` | `GanttRow`, `ganttRows()` | Struct, function | 13 / 2 and 3 / 1 | A row of the panel, not of the column |
| `TimelineTree` | `GanttTree` | Class | 4 / 0 | Same |
| `refreshTimeline` in the dock | `refreshGantt` | Member | 6 / 0 | It refreshes the panel |

**Group 3. State commands**

| Current | Proposed | Kind | Location | Reason |
| --- | --- | --- | --- | --- |
| `WorkspaceEditing::erase` | `removeNode` | Function | [workspaceEditing.h:34](../../src/workspace/workspaceEditing.h#L34) | Match `removeGraph` and the menu text |
| `WorkspaceEditing::add` | `addNode` | Function | [workspaceEditing.h:33](../../src/workspace/workspaceEditing.h#L33) | "Add" what? `addGraph` is beside it |
| `WorkspaceEditing::select` | `requestSelection` | Function | [workspaceEditing.h:28](../../src/workspace/workspaceEditing.h#L28) | It does not check the ID, `selectNode` does. The names hide that |
| `setExecution` | `setOptions` | Function, 5 / 0 | [workspaceExecution.h:33](../../src/workspace/workspaceExecution.h#L33) | Pairs with `options()` |
| `setLive` | `setLiveUpdates` | Function, 4 / 0 | [workspaceExecution.h:34](../../src/workspace/workspaceExecution.h#L34) | Pairs with `liveUpdates()` |
| `cancelRun` | `cancel` | Function, 3 / 1 | [workspaceExecution.h:36](../../src/workspace/workspaceExecution.h#L36) | Pairs with `start()` |

**Group 4. UI members**

| Current | Proposed | Location | Reason |
| --- | --- | --- | --- |
| `editor` | `workspaceWidget` | [workspaceFileDialogs.h:30](../../src/workspace/ui/workspaceFileDialogs.h#L30) | Every other class uses this name |
| `owner` | `settingsButton` | [workspaceRunSettings.h:33](../../src/workspace/ui/workspaceRunSettings.h#L33) | Elsewhere `owner` is the guarded widget |
| `flows` | `workflowMenu` | [workspaceToolbar.h:54](../../src/workspace/ui/workspaceToolbar.h#L54) | Matches its object name |
| `state` in the log | `workspaceState` | [workspaceLogWidget.cpp:117](../../src/workspace/ui/workspaceLogWidget.cpp#L117) | Every other class uses this name |

**Group 5. Flow internals**

| Current | Proposed | Kind | Uses | Reason |
| --- | --- | --- | --- | --- |
| `workspaceHelpers.*` | `documentIds.*` | Files | 5 includes | It holds three functions, all about IDs of nodes, graphs and components |
| `detail::identifier` | `isIdentifier` | Function | 16 / 0 | It returns a bool |
| `ComponentLibrary::fromGraph` | `takeFromGraph` | Function | 4 / 0 | Reads like a factory, but moves definitions out of a graph |
| `RunEvent::node` | `step` | Member | [runWorkers.h:25](../../src/flow/execution/runWorkers.h#L25) | It is the index of a compiled step |
| `RunEvent::number` | `progressOrTime` | Member | [runWorkers.h:29](../../src/flow/execution/runWorkers.h#L29) | Two meanings, explained only by a comment |
| `RunScheduler::states`, `guarded`, `held` | `stepSlots`, `nonReentrantRunning`, `heldResources` | Members | [runScheduler.h:46-51](../../src/flow/execution/runScheduler.h#L46-L51) | The current names need the `.cpp` to be understood. Do not use `slots`: Qt defines it as a macro |
| local `stepOf` | `stepIds` | Variable | [runnerReport.cpp:124](../../src/flow/execution/runnerReport.cpp#L124) | Hides the function `stepOf` |

**Breaking renames, not recommended.** `removeComponent(int)` with `removeComponentVersion(qint64)`, and the pair `withoutComponent` with `withoutComponentVersion`, exist only for the wider version type. `"schema"` in candidate rows means a port type ([component.cpp:222](../../src/flow/component.cpp#L222), [component.cpp:230](../../src/flow/component.cpp#L230)). Change these only if you make a breaking release for another reason.

## 5. Vocabulary

| Term | Meaning | Where the code or guide departs |
| --- | --- | --- |
| Graph | Nodes and edges, one document | "Pipeline" is used for running it. Keep "pipeline" for the Run button and its status only |
| Workflow | A graph saved under a name in the workflow library | None |
| Workspace | One graph with its view | None. The recovery file is named `workspace.json` but holds a project; this is documented |
| Project | Several graphs, a component library and a view for each graph | None |
| Component | A small graph behind chosen inputs, outputs and controls | None |
| Instance | A node that uses a component | None |
| Step type | A registered kind of work with ports and methods | The guide still says "contract" ([architecture.md:315](../../docs/architecture.md#L315), [architecture.md:320](../../docs/architecture.md#L320), [architecture.md:845-846](../../docs/architecture.md#L845-L846), [architecture.md:1142](../../docs/architecture.md#L1142), [architecture.md:1279](../../docs/architecture.md#L1279)). The C++ type is `Step` |
| Node | One box in a graph | The guide's glossary treats step and node as the same ([architecture.md:1278](../../docs/architecture.md#L1278)) |
| Step | One unit of work in a run: a node, or an inner step of an instance | Used for nodes in the texts listed in C13 |
| Method | One versioned way to run a step type | Two messages say "algorithm" ([validation.cpp:109](../../src/flow/validation.cpp#L109), [validation.cpp:124](../../src/flow/validation.cpp#L124)). The JSON key `algorithm` stays |
| Tool | An instance shown in Use mode | None |

## 6. Status of the earlier plan

| Item | Status | What is left |
| --- | --- | --- |
| R1, R2, R3, R5, R6, R7, R8, R14, R15, R16 | Done | Nothing |
| R4 | Done, except an optional part | `compatibleOutputs` was not added. [inspection.cpp:220-235](../../src/workspace/ui/workspaceInspectorPanel.cpp#L220-L235) still tests every output one by one |
| R9 | Mostly done | Painting still repeats the geometry (C2) |
| R10 | Mostly done | `viewTools` is still public (C14) |
| R11 | Mostly done | One repeated loop (C14) and raw view keys (C3) |
| R12 | Partly done | Two flags (C6) |
| R13 | Partly done | `flattenGraph` moved and has a typed result, but is still 117 lines (C11) |

| Bug | Status |
| --- | --- |
| B1, B2, B4, B6, B7, B9, B10, B11 | Fixed |
| B3 | Fixed. A full cache drops results of the current run last |
| B5 | **Open.** Unknown keys at the top level of a workspace file are lost ([workspaceData.cpp:55](../../src/flow/persistence/workspaceData.cpp#L55)). The guide says they are kept ([architecture.md:174](../../docs/architecture.md#L174), [architecture.md:1253](../../docs/architecture.md#L1253)) |
| B8 | Fixed. Duplicates, an empty ID and a version below 1 are refused |

The steps in `json-ownership-review.md` have landed. One small gap remains: the guide does not say that an exported workspace leaves out the Use mode choice, as that review recommended.

## 7. Bugs found

All from reading the code. None was reproduced at the time. All five are fixed, each with a test that failed first.

| ID | Bug | Input that triggers it | Where | Severity |
| --- | --- | --- | --- | --- |
| N1 | A cancelled step gets the green line that the README says means "worked" ([README](../../README.md), "After a run, the line at the bottom…"). Waiting and running steps are green too | Run a slow step, then press **Cancel pipeline** | [canvasWidget.cpp:59-66](../../src/workspace/ui/canvasWidget.cpp#L59-L66) | Medium |
| N2 | `exclusive` is ignored unless it is a list, so two steps that must not overlap can run together | Register a method from Python with `"execution": {"reentrant": True, "exclusive": "camera"}`, then run in parallel | [runtime.cpp:101-102](../../src/runtime/runtime.cpp#L101-L102) | Medium |
| N3 | Other registration values of the wrong type are replaced without a message: a text `min` or `max` becomes 0, `threadLimit` becomes 1, and an `execution` that is not an object is ignored | `"min": "5"` | [runtime.cpp:76-79](../../src/runtime/runtime.cpp#L76-L79), [runtime.cpp:97-100](../../src/runtime/runtime.cpp#L97-L100) | Low |
| N4 | A method without `module` or `function` is accepted and fails only when it runs. The SDK always sends both, so this affects only direct users of `smartflow-run` | A `methods` entry with only `method` | [runtime.cpp:121](../../src/runtime/runtime.cpp#L121) | Low |
| N5 | A long input name and a long output name in the same row are drawn over each other on a card, because each may use the full text width. Found while doing C2 | A step type with an input and an output of about 20 characters each | `CanvasWidget::paintCards` in [canvasWidget.cpp](../../src/workspace/ui/canvasWidget.cpp) | Low |

**Accessibility gaps**, all closed. The canvas now describes the card or port that has the keyboard focus.

- The step chooser has no accessible name ([workspaceGraphPanel.cpp:29-32](../../src/workspace/ui/workspaceGraphPanel.cpp#L29-L32)).
- The timeline buttons "−" and "+" have no name or tooltip ([gantt.cpp:171-172](../../src/workspace/ui/workspaceGanttPanel.cpp#L171-L172)). The same buttons on the graph have both ([workspaceGraphPanel.cpp:65-66](../../src/workspace/ui/workspaceGraphPanel.cpp#L65-L66)).
- A parameter error is shown under its field but not linked to it for a screen reader ([parameterForm.cpp:143-154](../../src/workspace/ui/parameterForm.cpp#L143-L154)).
- The canvas draws its cards itself and exposes only the name "Graph canvas" ([canvasWidget.cpp:35](../../src/workspace/ui/canvasWidget.cpp#L35)). Keyboard use works, but a screen reader does not hear which card has focus. This one is larger than the others.

## 8. Checked and left alone

| Area | Reason |
| --- | --- |
| Scheduler, session, workers, previews, plan, Python worker | Small classes with one job each |
| `WorkspaceState` as a struct with public parts, history, recovery, `publish` | Reviewed in the earlier plan, and nothing has changed since |
| JSON objects as the document model | Unknown keys must survive a round trip |
| `valueText` repeated in [imageViewerWidget.cpp:42-46](../../src/app/desktop/imageViewerWidget.cpp#L42-L46) | The desktop Viewer stands for a host and uses only public headers |
| `QString::fromUtf8(e.what())`, 27 times in the workspace | One short, clear expression. A helper would save nothing |
| Nine callbacks on `CanvasWidget` | They keep the canvas free of workspace state. Only the two public data members need work |
| Different lock waits, 100 and 200 ms ([workspaceRecovery.cpp:105](../../src/workspace/workspaceRecovery.cpp#L105), [workspaceWorkflowLibrary.cpp:48](../../src/workspace/workspaceWorkflowLibrary.cpp#L48)) | Two different files with different use |
| Log levels and categories as text ([workspaceLog.cpp:267-274](../../src/workspace/workspaceLog.cpp#L267-L274), [workspaceLogWidget.cpp:150-151](../../src/workspace/ui/workspaceLogWidget.cpp#L150-L151)) | Shown to the user as they are, and used in two files only |
| `widgetHelpers.h` and `internal.h` | The style guide names the first as the example. The second is small and private |
| Build files, presets, boundary checker, SDK | Clear and commented |
| Workspace tests | Already split by area |

**Rules to reconsider:** none. One rule could be added: a class that builds a workspace panel but is not itself a widget ends in `Panel`.

## 9. Order of work and decisions

| Step | Work | Role |
| --- | --- | --- |
| 1 | N1 and N2, one commit each, with a failing test first | `ui-builder`, `domain-builder` |
| 2 | C2, C3 and the cleanups in C14 | `ui-builder` for the UI, `domain-builder` for state |
| 3 | C4, then rename groups 1 and 2 (C7) | `ui-builder` |
| 4 | C1, first without changing pixels, then the values that need the screen | `ui-builder` |
| 5 | C5, then C9 and C10 | `domain-builder` |
| 6 | C6, C8 and rename groups 3 to 5 | `domain-builder`, `ui-builder` |
| 7 | C11 and C12, when you next work in those files | Either |

Steps 2 to 7 change no behavior except the second half of C1. Each needs the `core` and `workspace` suites. C9 also needs the installed SDK checks, because it adds to public headers. Steps 3 and 5 need the PDF refresh described in section 4.

**Decisions**

1. **How far to go?** Recommended: steps 1 to 4. They fix the two bugs and settle the UI layer. Steps 5 to 7 are worth doing only when you work in those files anyway.
2. **What color should a cancelled step have?** Recommended: the grey used for skipped, since neither produced a result.
3. **Gantt or timeline, and node or step?** Recommended: "Gantt" for the panel and "timeline" for its bar column. "Node" for a box in the graph and "step" for work in a run.
4. **What should a wrong value in a step registration do?** Recommended: refuse it with a message, as unknown keys already are. A host with such a mistake then sees an error when it runs a graph.
5. **B3, B5 and the rest of B8.** Recommended: the same answers as in the earlier plan: keep the current run's results in the cache, keep unknown keys, and refuse an empty ID or a version below 1. B3 and B8 are done. B5 is storage code and stays open.
