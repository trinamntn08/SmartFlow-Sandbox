# C++ coding style

This file is the source of truth for SmartFlow Sandbox C++ style. Add or refine rules in the relevant section as conventions evolve. See the [README](../README.md#c-formatting) for formatting and header check commands.

## Headers and source files

- Start C++ headers with `#pragma once`.
- Put a module's class or function declarations in its matching source `.h` and their out-of-line definitions in the adjacent `.cpp`. Include the matching header first. The desktop and runner `main.cpp` entry points are exempt. Small header-only helpers can keep their definitions in the header.
- Keep public SDK entry headers distinct from source headers. Workspace implementation files use [workspaceWidget.h](../src/workspace/ui/workspaceWidget.h), which declares `WorkspaceWidget`. Hosts use [workflowWorkspaceWidget.h](../include/smartflow/workflowWorkspaceWidget.h), which exposes `WorkflowWorkspaceWidget` using the declaration shipped with the SDK.

## Names and declarations

- Use descriptive identifiers and explicit types for ordinary variable declarations. Named lambda variables can use `auto`.
- Declare one variable per statement. Use brace initialization when it preserves the intended type, overload and conversion. Keep loop-local scope and function parameter defaults intact.
- Use lower camel case for production C++ filenames and the `Widget` suffix for dedicated widget modules and their main classes. Use short, descriptive names for shared helpers, such as [widgetHelpers.h](../src/workspace/ui/widgetHelpers.h) and its `widget_helpers` namespace.

## Control flow and comments

- Use `if`/`else` when a condition determines which variable or field receives an assignment.
- Use a short `/// @brief` above a class or struct when its role needs explanation. Describe what it does or holds.

## Workspace state

- Keep project data and history in `ProjectState`, execution state in `RunState`, and widget references in `WorkspaceWidgets`. These groups are declared in [workspaceState.h](../src/workspace/workspaceState.h).

## Renames

- Check related comments, filenames, includes, build references, tests and docs. Preserve names with compatibility requirements unless the task calls for changing them.
