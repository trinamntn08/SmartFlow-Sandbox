#include "internal.h"
#include "graphData.h"
#include "graphTypes.h"
#include "stepRegistry.h"
#include <QRegularExpression>
#include <stdexcept>

namespace smartflow
{
void detail::fail(const QString& message)
{
    throw std::runtime_error(message.toStdString());
}

bool detail::identifier(const QJsonValue& value)
{
    // $ would also match in front of a line break at the end of the ID.
    static const QRegularExpression pattern{QString("^[a-zA-Z0-9][a-zA-Z0-9_.-]{0,%1}\\z").arg(graphIdLimit - 1)};
    return value.isString() && pattern.match(value.toString()).hasMatch();
}

QString detail::referenceKey(const Object& reference)
{
    const VersionedReference typed{VersionedReference::fromJson(reference)};
    return typed.id + "@" + QString::number(typed.version);
}

// One output is the whole value. Several are read from an object keyed by port name.
static Object collectOutputPorts(const QList<Port>& declared, const QJsonValue& value, const Registry* registry)
{
    const bool keyed{declared.size() > 1};
    const Object values{keyed ? value.toObject() : Object{}};
    Object ports;
    for (const Port& port : declared)
    {
        const QJsonValue portValue{keyed ? values.value(port.name) : value};
        if (keyed && portValue.isUndefined())
        {
            if (registry)
                detail::fail("Missing output " + port.name + ".");
            continue;
        }
        if (registry)
        {
            const QString issue{registry->outputIssue(port.type, portValue)};
            if (!issue.isEmpty())
                detail::fail("Output " + port.name + ": " + issue);
        }
        ports[port.name] = portValue;
    }
    return ports;
}

Object detail::outputPorts(const QList<Port>& declared, const QJsonValue& value)
{
    return collectOutputPorts(declared, value, nullptr);
}

Object detail::settledOutputPorts(const Registry& registry, const QList<Port>& declared, const QJsonValue& value)
{
    return collectOutputPorts(declared, value, &registry);
}
} // namespace smartflow
