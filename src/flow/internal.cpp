#include "internal.h"
#include "graphTypes.h"
#include "stepDescriptors.h"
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
    static QRegularExpression pattern{"^[a-zA-Z0-9][a-zA-Z0-9_.-]{0,79}\\z"};
    return value.isString() && pattern.match(value.toString()).hasMatch();
}

QString detail::referenceKey(const Object& reference)
{
    const VersionedReference typed{VersionedReference::fromJson(reference)};
    return typed.id + "@" + QString::number(typed.version);
}

// A single output uses the whole value. An outputs declaration uses the value keyed by port.
static Object collectOutputPorts(const detail::StepTypePorts& stepType, const QJsonValue& value,
                                 const Registry* registry)
{
    const bool keyed{stepType.outputForm == detail::OutputForm::Keyed};
    const Object values{keyed ? value.toObject() : Object{}};
    Object ports;
    for (auto declaration{stepType.outputs.constBegin()}; declaration != stepType.outputs.constEnd(); ++declaration)
    {
        const QString name{declaration.key()};
        const QJsonValue portValue{keyed ? values.value(name) : value};
        if (keyed && portValue.isUndefined())
        {
            if (registry)
                detail::fail("Missing output " + name + ".");
            continue;
        }
        if (registry)
        {
            const QString issue{registry->outputIssue(declaration.value().toString(), portValue)};
            if (!issue.isEmpty())
                detail::fail("Output " + name + ": " + issue);
        }
        ports[name] = portValue;
    }
    return ports;
}

Object detail::outputPorts(const StepTypePorts& stepType, const QJsonValue& value)
{
    return collectOutputPorts(stepType, value, nullptr);
}

Object detail::settledOutputPorts(const Registry& registry, const StepTypePorts& stepType, const QJsonValue& value)
{
    return collectOutputPorts(stepType, value, &registry);
}
} // namespace smartflow
