#include "runtime.h"
#include <smartflow/pythonOperation.h>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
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

static void requireKeys(const Object& entry, const QString& what, const QStringList& needed, const QStringList& allowed)
{
    for (const QString& key : needed)
        if (!entry.contains(key))
            throw std::runtime_error((what + " needs " + key + ".").toStdString());
    for (const QString& key : entry.keys())
        if (!needed.contains(key) && !allowed.contains(key))
            throw std::runtime_error((what + " has an unknown key " + key + ".").toStdString());
}

static Array listOf(const Object& entry, const QString& key, const QString& what)
{
    const QJsonValue value{entry.value(key)};
    if (!value.isUndefined() && !value.isArray())
        throw std::runtime_error((what + " needs a list of " + key + ".").toStdString());
    return value.toArray();
}

static QList<Port> portsFrom(const Object& step, const QString& key, const QString& what)
{
    QList<Port> ports;
    for (const QJsonValue value : listOf(step, key, what))
    {
        const auto port{value.toObject()};
        requireKeys(port, "A port of " + what, {"name", "type"}, {"optional"});
        ports.append({port["name"].toString(), port["type"].toString(), port["optional"].toBool()});
    }
    return ports;
}

// The JSON type of the default value decides the kind of a parameter.
static ParameterKind kindFrom(const Object& parameter)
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
        number.min = parameter["min"].toDouble();
    if (parameter.contains("max"))
        number.max = parameter["max"].toDouble();
    return number;
}

static Method methodFrom(const Object& declared, const QString& stepName)
{
    const QString what{stepName + " method " + declared["id"].toString()};
    requireKeys(declared, what, {"id"}, {"version", "title", "parameters", "execution"});
    Method method;
    method.id = declared["id"].toString();
    method.version = declared["version"].toInteger(1);
    method.title = declared["title"].toString(method.id);
    for (const QJsonValue value : listOf(declared, "parameters", what))
    {
        const auto parameter{value.toObject()};
        requireKeys(parameter, "A parameter of " + what, {"name", "default"}, {"label", "min", "max"});
        method.parameters.append({parameter["name"].toString(), parameter["label"].toString(), kindFrom(parameter)});
    }
    const auto execution{declared["execution"].toObject()};
    requireKeys(execution, "The execution of " + what, {}, {"reentrant", "threadLimit", "exclusive"});
    method.execution.reentrant = execution["reentrant"].toBool();
    method.execution.threadLimit = execution["threadLimit"].toInt(1);
    for (const QJsonValue name : execution["exclusive"].toArray())
        method.execution.exclusive.append(name.toString());
    return method;
}

void addPython(Registry& registry, const Object& declared, const Array& methods, QString interpreter)
{
    const QString what{"Step " + declared["id"].toString()};
    requireKeys(declared, what, {"id"}, {"version", "title", "inputs", "outputs"});
    Step step;
    step.id = declared["id"].toString();
    step.version = declared["version"].toInteger(1);
    step.title = declared["title"].toString(step.id);
    step.inputs = portsFrom(declared, "inputs", what);
    step.outputs = portsFrom(declared, "outputs", what);
    // Turn the host's trusted module and function registrations into native operations.
    for (const QJsonValue value : methods)
    {
        const auto entry{value.toObject()};
        Method method{methodFrom(entry["method"].toObject(), what)};
        method.run = pythonOperation(interpreter, worker(), entry["module"].toString(), entry["function"].toString());
        step.methods.append(std::move(method));
    }
    registry.add(std::move(step));
}
} // namespace runtime
