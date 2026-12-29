# C++ coding style

This file is the source of truth for SmartFlow Sandbox C++ style. Add or refine rules in the relevant section as conventions evolve. See the [README](../README.md#c-formatting) for formatting and header check commands.

## Headers and source files

- Start C++ headers with `#pragma once`.
- Put a module's class or function declarations in its matching source `.h` and their out-of-line definitions in the adjacent `.cpp`. Include the matching header first. The desktop and runner `main.cpp` entry points are exempt. Small header-only helpers can keep their definitions in the header.
- Every `.cpp` under `src/` has its declarations in the `.h` next to it, public or not. Public headers in `include/smartflow/` only forward: `include/smartflow/<module>.h` contains `#pragma once` and `#include <smartflow/detail/<module>.h>`, and CMake's `smartflow_public_header()` maps that detail header to the `src/` header and installs it. A public module has one name everywhere, named after what it declares, for example `src/flow/component.h` for `Component` and `src/workspace/ui/workflowWorkspaceWidget.h` for `WorkflowWorkspaceWidget`. `types.h` and `flow.h` are the only real headers in `include/smartflow/`. `tools/check_cpp_headers.py` checks this layout.

## Names and declarations

- Use descriptive identifiers. Use `auto` only when the initializer states the type, such as `toObject()`, `toArray()`, `toString()`, a cast, `std::make_unique`, `new`, a constructor call or an iterator, and for named lambdas. Write the type explicitly otherwise, for example for results of project functions, numeric values and references to shared state.
- Declare one variable per statement. Use brace initialization when it preserves the intended type, overload and conversion. Keep loop-local scope and function parameter defaults intact.
- Copy or move a `QJsonArray` with `=` initialization. Brace initialization can select the initializer-list constructor and create an array containing the original array.
- Use lower camel case for production C++ filenames and the `Widget` suffix for dedicated widget modules and their main classes. Use short, descriptive names for shared helpers, such as [widgetHelpers.h](../src/workspace/ui/widgetHelpers.h) and its `widget_helpers` namespace.
- End the name of a class that builds a workspace panel, but is not a widget itself, in `Panel`, for example `WorkspaceInspectorPanel` in `workspaceInspectorPanel.h`.

## Control flow and comments

- Use `if`/`else` when a condition determines which variable or field receives an assignment.
- Use a short `/// @brief` above a class or struct when its role needs explanation. Describe what it does or holds.

## Workspace state

- Use the shared [graph limits](../src/flow/graphData.h) and [project view keys and bounds](../src/flow/persistence/projectView.h) in persistence and the workspace. Read component data with the [component helpers](../src/flow/component.h).

- [workspaceState.h](../src/workspace/workspaceState.h) retains the project in `ProjectState` and derives the active graph and workspace from it. It holds execution state in [WorkspaceExecution](../src/workspace/workspaceExecution.h), and the editing and file commands. [History](../src/workspace/workspaceHistory.h), [recovery](../src/workspace/workspaceRecovery.h) and [named workflows](../src/workspace/workspaceWorkflowLibrary.h) encapsulate their own state. Editing, execution, file and component commands live next to it and include no `ui/` header or Qt dialog.
- `WorkspaceStartup` carries the state inputs from the public widget options. Compile that state in the private `WorkspaceStateObjects` target with Flow, Qt Core and Concurrent. The widget includes those objects. The include and export check runs as `boundaries` in CTest. [Build targets](../CMakeLists.txt) · [Boundary checker](../tools/check_boundaries.py)
- Keep graph transformations in functions that return candidate graphs. Let the editing command validate, record undo history and publish the accepted workspace. Reuse the saved view helpers and card geometry when changing positions or the viewport. [Graph edits](../src/workspace/graphEdits.h) · [Saved view](../src/workspace/workspaceView.h) · [Card geometry](../src/workspace/cardGeometry.h)
- Commands publish UI updates through internal `WorkspaceState` signals. `WorkflowWorkspaceWidget` connects them directly to `WorkspaceUi` so controls update synchronously. State owns startup recovery and publishes validation issues. The UI chooses file paths and names and passes them to `WorkspaceFiles`.
- Publish host notifications through `WorkspaceState` signals. The public widget forwards those signals on the UI thread. A direct host receiver can delete the workspace widget. Guard any continued publication or state access with a lifetime check after emitting.
- Complete local input state before dispatching a callback that can replace the document or delete the workspace widget. Keep the callable and any refusal text needed afterward in the scope of the operation.
- `WorkspaceUi` assembles the toolbar and panels and routes state updates to them. Each UI module constructs its controls, keeps the references it needs, and maintains its own display state. The dock uses borrowed panel widgets and edit callbacks, and the run-settings popup takes its scheduling state from `WorkspaceExecution`. [Workspace UI](../src/workspace/ui/workspaceUi.h) · [Dock](../src/workspace/ui/workspaceDock.h) · [Run settings](../src/workspace/ui/workspaceRunSettings.h)
- `WorkflowWorkspaceWidget` owns the state and view together. Its private implementation silences control callbacks before state teardown joins the worker. The view stays alive through state teardown, and Qt destroys the child widgets afterward.

## Qt widgets

- Group Qt signal connections in named `connect…` functions. Call them from the constructor or setup step that creates the sender. Connect controls and job watchers created later at their own setup points. Preserve the receiver context, connection type, and ordering when moving existing wiring.
- Take the margins, spacing and control heights that panels share from [layoutMetrics.h](../src/workspace/ui/layoutMetrics.h), and build repeated pieces with [widgetHelpers.h](../src/workspace/ui/widgetHelpers.h). Keep a value that is used once next to its use.
- Use Qt layouts and widget APIs for control sizing, spacing and typography. Keep native UI styling in Qt widget, font and palette APIs without Qt stylesheets. Use palette roles for canvas and timeline surfaces, text and focus. Use plain text for labels and messages that display workflow data or diagnostics.

## Renames

- Check related comments, filenames, includes, build references, tests and docs. Preserve names with compatibility requirements unless the task calls for changing them.
