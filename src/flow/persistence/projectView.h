#pragma once
#include <smartflow/types.h>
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
inline constexpr const char* graphPanel{"graph"};
inline constexpr const char* viewerPanel{"viewer"};
inline constexpr const char* ganttPanel{"gantt"};
inline constexpr const char* inspectorPanel{"inspector"};
inline constexpr double minColumn{27.};
inline constexpr double maxColumn{73.};
inline constexpr double minRow{30.};
inline constexpr double maxRow{75.};
inline constexpr double minZoom{.25};
inline constexpr double maxZoom{2.};
inline constexpr double defaultColumn{56.};
inline constexpr double defaultRow{63.};
inline constexpr double defaultZoom{.75};
} // namespace project_view

// Projects a graph and its saved view into workspace JSON before defaults and validation.
Object storedWorkspace(const Object& project, const QJsonValue& graph);
Object readProjectWithNotices(Object project, bool imported, QStringList* notices);
Object withWorkspaceNotices(Object project, const Object& workspace, QStringList* notices);
Object withGraphNotices(Object project, const Object& graph, QStringList* notices);
} // namespace smartflow::detail
