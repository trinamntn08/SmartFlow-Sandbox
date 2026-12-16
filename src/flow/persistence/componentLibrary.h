#pragma once
#include <smartflow/types.h>
#include <QtCore/QString>

namespace smartflow::detail
{
// Match the exact version stored in the library, including values beyond the legacy int API.
inline Object withoutComponentVersion(Object project, const QString& id, qint64 version)
{
    Array retained;
    for (const QJsonValue value : project.value("components").toArray())
    {
        const auto component{value.toObject()};
        if (component["id"] != id || component["version"] != QJsonValue{version})
            retained.append(value);
    }
    project["components"] = retained;
    return project;
}
} // namespace smartflow::detail
