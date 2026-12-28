#include "runtime.h"
#include <smartflow/pythonOperation.h>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <climits>
#include <cmath>
#include <stdexcept>
#include <utility>

using namespace smartflow;

namespace runtime
{
QString prefix()
{
    return QDir::cleanPath(QCoreApplication::applicationDirPath() + "/..");
}

QString python()
{
#ifdef Q_OS_WIN
    return prefix() + "/libexec/python/python.exe";
#else
    const QString buildInterpreter{prefix() + "/libexec/python/python3"};
    if (QFileInfo(buildInterpreter).isExecutable())
        return buildInterpreter;
    return "python3";
#endif
}

QString worker()
{
    return prefix() + "/python/smartflow/worker.py";
}

static void require(bool valid, const QString& what, const QString& expected)
{
    if (!valid)
        throw std::runtime_error((what + " needs " + expected + ".").toStdString());
}

static void requireKeys(const Object& entry, const QString& what, const QStringList& needed, const QStringList& allowed)
{
    for (const QString& key : needed)
        require(entry.contains(key), what, key);
    for (const QString& key : entry.keys())
        if (!needed.contains(key) && !allowed.contains(key))
            throw std::runtime_error((what + " has an unknown key " + key + ".").toStdString());
}

// An absent key is accepted and returns an undefined value, so the caller's default applies.
static QJsonValue valueOf(const Object& entry, const QString& key, const QString& what, QJsonValue::Type type,
                          const QString& expected)
{
    const QJsonValue value{entry.value(key)};
    require(value.isUndefined() || value.type() == type, what, expected + " " + key);
    return value;
}

// An absent key returns the fallback. The text may be empty: the registry refuses an empty ID or name.
static QString optionalText(const Object& entry, const QString& key, const QString& what, const QString& fallback = {})
{
    return valueOf(entry, key, what, QJsonValue::String, "text for").toString(fallback);
}

static qint64 versionOf(const Object& entry, const QString& what)
{
    const QJsonValue version{valueOf(entry, "version", what, QJsonValue::Double, "a whole number for")};
    // A fraction or a number beyond 64 bits converts to whichever fallback is given.
    require(version.isUndefined() || version.toInteger(0) == version.toInteger(1), what, "a whole number for version");
    return version.toInteger(1);
}

static QString textOf(const Object& entry, const QString& key, const QString& what)
{
    const auto text{entry.value(key).toString()};
    require(!text.isEmpty(), what, "text for " + key);
    return text;
}

static Array listOf(const Object& entry, const QString& key, const QString& what)
{
    return valueOf(entry, key, what, QJsonValue::Array, "a list of").toArray();
}

static QList<Port> portsFrom(const Object& step, const QString& key, const QString& what)
{
    QList<Port> ports;
    for (const QJsonValue value : listOf(step, key, what))
    {
        const auto port{value.toObject()};
        const QString owner{"A port of " + what};
        requireKeys(port, owner, {"name", "type"}, {"optional"});
        ports.append({optionalText(port, "name", owner), optionalText(port, "type", owner),
                      valueOf(port, "optional", owner, QJsonValue::Bool, "true or false for").toBool()});
    }
    return ports;
}

// The JSON type of the default value decides the kind of a parameter.
static ParameterKind kindFrom(const Object& parameter, const QString& what)
{
    const QJsonValue fallback{parameter["default"]};
    if (fallback.isBool())
        return Toggle{fallback.toBool()};
    if (fallback.isString())
        return Text{fallback.toString()};
    if (!fallback.isDouble())
        return Json{fallback};
    Number number{fallback.toDouble()};
    if (parameter.contains("min"))
        number.min = valueOf(parameter, "min", what, QJsonValue::Double, "a number for").toDouble();
    if (parameter.contains("max"))
        number.max = valueOf(parameter, "max", what, QJsonValue::Double, "a number for").toDouble();
    return number;
}

static Method methodFrom(const Object& declared, const QString& stepName)
{
    Method method;
    method.id = optionalText(declared, "id", "A method of " + stepName);
    const QString what{stepName + " method " + method.id};
    requireKeys(declared, what, {"id"}, {"version", "title", "parameters", "execution"});
    method.version = versionOf(declared, what);
    method.title = optionalText(declared, "title", what, method.id);
    for (const QJsonValue value : listOf(declared, "parameters", what))
    {
        const auto parameter{value.toObject()};
        const QString owner{"A parameter of " + what};
        requireKeys(parameter, owner, {"name", "default"}, {"label", "min", "max"});
        method.parameters.append({optionalText(parameter, "name", owner), optionalText(parameter, "label", owner),
                                  kindFrom(parameter, owner)});
    }
    const auto execution{valueOf(declared, "execution", what, QJsonValue::Object, "an object for").toObject()};
    const QString policy{"The execution of " + what};
    requireKeys(execution, policy, {}, {"reentrant", "threadLimit", "exclusive"});
    method.execution.reentrant =
        valueOf(execution, "reentrant", policy, QJsonValue::Bool, "true or false for").toBool();
    const double threadLimit{
        valueOf(execution, "threadLimit", policy, QJsonValue::Double, "a whole number for").toDouble(1)};
    require(threadLimit == std::floor(threadLimit), policy, "a whole number for threadLimit");
    // A host may pass a number beyond the int range to mean no limit.
    method.execution.threadLimit = int(qBound<double>(INT_MIN, threadLimit, INT_MAX));
    for (const QJsonValue name : listOf(execution, "exclusive", policy))
    {
        require(name.isString(), policy, "text for each name in exclusive");
        method.execution.exclusive.append(name.toString());
    }
    return method;
}

void addPython(Registry& registry, const Object& declared, const Array& methods, QString interpreter)
{
    Step step;
    step.id = optionalText(declared, "id", "A step");
    const QString what{"Step " + step.id};
    requireKeys(declared, what, {"id"}, {"version", "title", "inputs", "outputs"});
    step.version = versionOf(declared, what);
    step.title = optionalText(declared, "title", what, step.id);
    step.inputs = portsFrom(declared, "inputs", what);
    step.outputs = portsFrom(declared, "outputs", what);
    // Turn the host's trusted module and function registrations into native operations.
    for (const QJsonValue value : methods)
    {
        const auto entry{value.toObject()};
        Method method{methodFrom(entry["method"].toObject(), what)};
        const QString owner{what + " method " + method.id};
        const QString module{textOf(entry, "module", owner)};
        const QString function{textOf(entry, "function", owner)};
        method.run = pythonOperation(interpreter, worker(), module, function);
        step.methods.append(std::move(method));
    }
    registry.add(std::move(step));
}
} // namespace runtime
