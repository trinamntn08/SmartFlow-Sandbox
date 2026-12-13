#include "internal.h"
#include "stepRegistry.h"
#include <QRegularExpression>
#include <cmath>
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
    const Object declared{outputsOf(contract)};
    const bool keyed{contract["outputs"].isObject()};
    const Object values{keyed ? value.toObject() : Object{}};
    Object ports;
    for (auto declaration{declared.begin()}; declaration != declared.end(); ++declaration)
    {
        const QString name{declaration.key()};
        const QJsonValue portValue{keyed ? values.value(name) : value};
        if (keyed && portValue.isUndefined())
        {
            if (kind == OutputValue::Settled)
                fail("Missing output " + name + ".");
            continue;
        }
        if (kind == OutputValue::Settled && declaration.value() == "number@1" &&
            (!portValue.isDouble() || !std::isfinite(portValue.toDouble())))
            fail("Output " + name + " must be a finite number.");
        ports[name] = portValue;
    }
    return ports;
}
} // namespace smartflow
