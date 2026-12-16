#pragma once
#include <QFlags>

namespace smartflow
{
/// @brief Identifies which parts of the active workspace changed.
enum class WorkspaceChange
{
    Document = 1 << 0,
    Selection = 1 << 1,
    Canvas = 1 << 2,
    Panels = 1 << 3,
    ComponentLibrary = 1 << 4,
    UseView = 1 << 5,
    GraphList = 1 << 6
};
Q_DECLARE_FLAGS(WorkspaceChanges, WorkspaceChange)
Q_DECLARE_OPERATORS_FOR_FLAGS(WorkspaceChanges)
} // namespace smartflow
