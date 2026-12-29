#include "stepRegistry.h"
#include "graphView.h"
#include "internal.h"
#include "stepRegistration.h"
#include <QtCore/QSet>
#include <cmath>
#include <exception>
#include <utility>

namespace smartflow
{
using detail::fail;
using detail::referenceKey;

static bool whole(double value)
{
    return std::isfinite(value) && std::trunc(value) == value;
}

QString Number::issue(double value) const
{
    if (!std::isfinite(value))
        return "Enter a number.";
    if (integer && !whole(value))
        return "Enter an integer.";
    if ((min && value < *min) || (max && value > *max))
        return "Value is outside the allowed range.";
    return {};
}

QString Parameter::typeIssue(const QJsonValue& value) const
{
    const Number* number{std::get_if<Number>(&kind)};
    if (number && number->integer && (!value.isDouble() || !whole(value.toDouble())))
        return name + " must be an integer.";
    if (value.type() != defaultValue(*this).type())
        return "invalid " + name + ".";
    return {};
}

Object ref(QString id, qint64 version)
{
    return {{"id", id}, {"version", version}};
}

// Reject a list that names two entries alike or leaves one without a name.
template <typename Entry> static void requireUniqueNames(const QList<Entry>& entries, const QString& what)
{
    QSet<QString> seen;
    for (const Entry& entry : entries)
    {
        if (entry.name.isEmpty())
            fail(what + " needs a name.");
        if (seen.contains(entry.name))
            fail(what + " " + entry.name + " is declared twice.");
        seen.insert(entry.name);
    }
}

// A graph cannot name an ID or version that fails here, so nothing could run the entry.
static void requireIdentity(const QString& id, qint64 version, const QString& what)
{
    if (id.isEmpty())
        fail(what + " needs an ID.");
    if (version < 1)
        fail(what + " needs a version of 1 or higher.");
}

void Registry::add(Step step)
{
    const QString key{referenceKey(ref(step.id, step.version))};
    requireIdentity(step.id, step.version, "Step type " + key);
    if (entries.contains(key))
        fail("Duplicate step type " + key);
    if (step.id == "smartflow.component")
        fail("The step type ID smartflow.component is reserved for component instances.");
    requireUniqueNames(step.inputs, key + " input");
    requireUniqueNames(step.outputs, key + " output");
    QSet<QString> methods;
    for (const Method& method : step.methods)
    {
        const QString methodKey{referenceKey(ref(method.id, method.version))};
        requireIdentity(method.id, method.version, key + " method " + methodKey);
        if (methods.contains(methodKey))
            fail(key + " method " + methodKey + " is declared twice.");
        methods.insert(methodKey);
        requireUniqueNames(method.parameters, key + " " + method.id + " parameter");
    }
    entries.insert(key, std::move(step));
}

const Step* Registry::step(Object reference) const
{
    auto entry{entries.constFind(referenceKey(reference))};
    return entry == entries.cend() ? nullptr : &entry.value();
}

const Method* Registry::method(const Step* step, Object reference) const
{
    const detail::VersionedReference requested{detail::VersionedReference::fromJson(reference)};
    if (step)
        for (const Method& method : step->methods)
            if (method.id == requested.id && method.version == requested.version)
                return &method;
    return nullptr;
}

QString draftParameterIssue(const QList<Parameter>& parameters, const Object& saved, DraftFields fields)
{
    return detail::parameterIssues(parameters, saved, {}, fields).value(0);
}

QString Registry::draftParameterIssue(const Object& graph, DraftFields fields) const
{
    const QString shape{detail::GraphView::shapeIssue(graph)};
    if (!shape.isEmpty())
        return shape;
    const detail::GraphView view{graph};
    const QString structure{view.structureIssue()};
    if (!structure.isEmpty())
        return structure;
    for (const detail::NodeView& node : view.nodes())
    {
        const Method* method{detail::resolveRegistration(*this, node.stepType(), node.method()).method};
        if (!method)
            continue;
        const QString issue{smartflow::draftParameterIssue(method->parameters, node.params(), fields)};
        if (!issue.isEmpty())
            return node.id().value + " " + issue;
    }
    return {};
}

QList<Step> Registry::steps() const
{
    return entries.values();
}

void Registry::addOutputValidator(QString type, OutputValidator validator)
{
    if (type.isEmpty() || !validator)
        fail("An output validator requires a type and a callback.");
    if (hasOutputValidator(type))
        fail("Duplicate output validator for " + type + ".");
    outputValidators.insert(type, std::move(validator));
}

bool Registry::hasOutputValidator(const QString& type) const
{
    return outputValidators.contains(type);
}

QString Registry::outputIssue(const QString& type, const QJsonValue& value) const
{
    if (type == "number@1" && (!value.isDouble() || !std::isfinite(value.toDouble())))
        return "Expected a finite number.";
    auto validator{outputValidators.constFind(type)};
    if (validator == outputValidators.cend())
        return {};
    try
    {
        return validator.value()(value);
    }
    catch (const std::exception& error)
    {
        const QString message{QString::fromUtf8(error.what())};
        if (!message.isEmpty())
            return message;
    }
    catch (...)
    {
    }
    return "The output validator threw an exception.";
}

const Port* findPort(const QList<Port>& ports, const QString& name)
{
    for (const Port& port : ports)
        if (port.name == name)
            return &port;
    return nullptr;
}

QStringList portNames(const QList<Port>& ports)
{
    QStringList names;
    for (const Port& port : ports)
        names.append(port.name);
    return names;
}

QJsonValue defaultValue(const Parameter& parameter)
{
    return std::visit([](const auto& kind) { return QJsonValue(kind.defaultValue); }, parameter.kind);
}

Object defaults(const Method& method)
{
    Object values;
    for (const Parameter& parameter : method.parameters)
        values.insert(parameter.name, defaultValue(parameter));
    return values;
}
} // namespace smartflow
