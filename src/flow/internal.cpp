#include "internal.h"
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
    static QRegularExpression pattern{"^[a-zA-Z0-9][a-zA-Z0-9_.-]{0,79}$"};
    return value.isString() && pattern.match(value.toString()).hasMatch();
}

QString detail::nodeId(const Object& endpoint)
{
    return endpoint["node"].toString();
}

QString detail::port(const Object& endpoint)
{
    return endpoint["port"].toString();
}

QString detail::referenceKey(const Object& reference)
{
    return reference["id"].toString() + "@" + QString::number(reference["version"].toInt());
}

Object detail::outputPorts(const Object& contract, const QJsonValue& value, OutputValue kind)
{
    Object declared{outputsOf(contract)};
    if (!contract["outputs"].isObject())
        return declared.isEmpty() ? Object{} : Object{{declared.begin().key(), value}};
    Object ports;
    for (const QString& name : declared.keys())
    {
        if (value.toObject().contains(name))
            ports[name] = value.toObject().value(name);
        else if (kind == OutputValue::Settled)
            fail("Missing output " + name + ".");
    }
    return ports;
}
} // namespace smartflow
