#pragma once
#include "../flow/persistence/projectView.h"
#include <smartflow/project.h>
#include <QPointF>
#include <utility>

namespace smartflow::workspace_view
{
inline QString selection(const Object& workspace)
{
    return workspace.value(detail::project_view::selectionKey).toString();
}

inline Object positions(const Object& workspace)
{
    return workspace.value(detail::project_view::positionsKey).toObject();
}

inline Object useSettings(const Object& project)
{
    return viewValue(project, "use").toObject();
}

inline QPointF position(const Object& positions, const QString& id)
{
    const auto saved{positions.value(id).toObject()};
    return {saved.value("x").toDouble(16), saved.value("y").toDouble(20)};
}

inline Object positionValue(QPointF point, Object saved = {})
{
    saved["x"] = point.x();
    saved["y"] = point.y();
    return saved;
}

inline Object viewportValue(QPointF offset, double scale, Object saved)
{
    saved = positionValue(offset, std::move(saved));
    saved["scale"] = scale;
    return saved;
}
} // namespace smartflow::workspace_view
