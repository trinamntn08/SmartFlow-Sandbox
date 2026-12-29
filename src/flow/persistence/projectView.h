#pragma once
#include <smartflow/types.h>
#include <smartflow/detail/workspaceDefaults.h>
#include <QtCore/QStringList>

namespace smartflow::detail
{
namespace project_view
{
inline constexpr const char* positionsKey{"positions"};
inline constexpr const char* selectionKey{"selection"};
inline constexpr const char* viewportKey{"viewport"};
inline constexpr const char* panelsKey{"panels"};
inline constexpr const char* columnKey{"column"};
inline constexpr const char* rowKey{"row"};
} // namespace project_view

// Projects a graph and its saved view into workspace JSON before defaults and validation.
Object storedWorkspace(const Object& project, const QJsonValue& graph);
Object readProjectWithNotices(Object project, bool imported, QStringList* notices);
Object withWorkspaceNotices(Object project, const Object& workspace, QStringList* notices);
Object withGraphNotices(Object project, const Object& graph, QStringList* notices);
} // namespace smartflow::detail
