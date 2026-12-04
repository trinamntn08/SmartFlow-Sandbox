#include "validation.h"
#include <smartflow/component.h>
#include <smartflow/registry.h>
#include <QSet>

namespace smartflow
{
static QString nodeId(Object entry)
{
    return entry["node"].toString();
}

static QString port(Object entry)
{
    return entry["port"].toString();
}

static QString label(Object reference)
{
    return reference["id"].toString() + "@" + QString::number(reference["version"].toInt());
}

Object outputsOf(const Object& contract)
{
    auto ports{contract["outputs"].toObject()};
    auto single{contract["output"].toObject()};
    if (single["port"].isString())
        ports[single["port"].toString()] = single["schema"];
    return ports;
}

QString wireIssue(const Object& graph, const Registry& registry, Object from, Object to)
{
    const auto src{contractOf(registry, findNode(graph, nodeId(from)))};
    const auto dst{contractOf(registry, findNode(graph, nodeId(to)))};
    auto output{outputsOf(src).value(port(from))};
    auto input{dst["inputs"].toObject().value(port(to))};
    if (!input.isString() || output != input)
        return QString("%1.%2 is incompatible with %3.%4. Choose matching port types.")
            .arg(nodeId(from), port(from), nodeId(to), port(to));
    // Search downstream from the destination to prevent a path back to the source.
    QStringList pending{nodeId(to)};
    QSet<QString> seen;
    while (!pending.isEmpty())
    {
        auto id{pending.takeLast()};
        if (id == nodeId(from))
            return "This connection would form a cycle through " + id + ".";
        if (seen.contains(id))
            continue;
        seen.insert(id);
        for (auto edgeValue : graph["edges"].toArray())
        {
            auto edge{edgeValue.toObject()};
            if (nodeId(edge["from"].toObject()) == id)
                pending.append(nodeId(edge["to"].toObject()));
        }
    }
    return {};
}

// The issues of one level: the graph itself, or the body of a component, whose exposed inputs are open.
static QStringList levelIssues(const Object& graph, const Registry& registry, const QSet<QString>& open,
                               const QString& scope)
{
    QStringList errors;
    QSet<QString> ids;
    QSet<QString> connected;
    for (auto edgeValue : graph["edges"].toArray())
    {
        auto edge{edgeValue.toObject()};
        auto to{edge["to"].toObject()};
        QString dest{nodeId(to) + "/" + port(to)};
        if (connected.contains(dest))
            errors << "Multiple connections into " + scope + dest;
        connected.insert(dest);
        auto error{wireIssue(graph, registry, edge["from"].toObject(), to)};
        if (!error.isEmpty())
            errors << scope + error;
    }
    for (auto nodeValue : graph["nodes"].toArray())
    {
        const auto node{nodeValue.toObject()};
        const auto contract{node["contract"].toObject()};
        const auto algorithmRef{node["algorithm"].toObject()};
        auto id{node["id"].toString()};
        if (ids.contains(id))
            errors << "Duplicate node ID " + scope + id;
        ids.insert(id);
        if (isInstance(node))
        {
            const auto component{node["component"].toObject()};
            auto issue{componentIssue(component)};
            if (!issue.isEmpty())
            {
                errors.prepend(scope + id + ": " + issue);
                continue;
            }
            if (contract["version"] != 1)
            {
                errors.prepend(scope + id + ": missing contract " + label(contract));
                continue;
            }
            if (algorithmRef["id"] != component["id"] || algorithmRef["version"] != component["version"])
            {
                errors.prepend(scope + id + ": component algorithm does not match its embedded definition.");
                continue;
            }
            for (QString section : {"inputs", "outputs", "controls"})
                for (auto interfaceValue : component[section].toArray())
                {
                    const auto entry{interfaceValue.toObject()};
                    const auto inner{findNode(component["graph"].toObject(), entry["node"].toString())};
                    const auto descriptor{section == "controls" ? algorithmOf(registry, inner)
                                                                : contractOf(registry, inner)};
                    if (descriptor.isEmpty())
                        continue; // the body check reports the missing registration
                    const auto fields{section == "controls" ? descriptor["parameters"].toObject()
                                      : section == "inputs" ? descriptor["inputs"].toObject()
                                                            : outputsOf(descriptor)};
                    const auto member{section == "controls" ? "param" : "port"};
                    if (!fields.contains(entry[member].toString()))
                        errors << scope + id + ": component " + section + " " + entry["id"].toString() +
                                      " refers to missing " + entry["node"].toString() + "." +
                                      entry[member].toString() + ".";
                }
        }
        else
        {
            auto* registeredStep{registry.step(contract)};
            auto* registeredAlgorithm{registry.algorithm(registeredStep, algorithmRef)};
            if (!registeredStep)
            {
                errors.prepend(scope + id + ": missing contract " + label(contract));
                continue;
            }
            if (!registeredAlgorithm || !registeredAlgorithm->invoke)
            {
                errors.prepend(scope + id + ": missing algorithm " + label(algorithmRef));
                continue;
            }
        }
        // Check required inputs and parameter values against the resolved implementation.
        const auto descriptor{contractOf(registry, node)};
        for (auto name : descriptor["inputs"].toObject().keys())
            if (!connected.contains(id + "/" + name) && !open.contains(id + "/" + name) &&
                !descriptor["optional"].toArray().contains(name))
                errors << scope + id + ": connect input " + name + ".";
        const auto fields{algorithmOf(registry, node)["parameters"].toObject()};
        const auto params{node["params"].toObject()};
        for (auto name : fields.keys())
        {
            auto field{fields[name].toObject()};
            auto defaultValue{field["default"]};
            QJsonValue value{params.contains(name) ? params.value(name) : QJsonValue(defaultValue)};
            if (value.type() != defaultValue.type() ||
                (value.isDouble() && ((field.contains("min") && value.toDouble() < field["min"].toDouble()) ||
                                      (field.contains("max") && value.toDouble() > field["max"].toDouble()))))
                errors << scope + id + ": invalid " + name + ".";
        }
    }
    return errors;
}

// An instance counts as one node of its graph, so a connection may not loop through it. Its body is
// checked like a graph of its own, and the steps of all instances share the run with the graph's own.
QStringList validate(const Object& graph, const Registry& registry)
{
    auto issue{structureIssue(graph)};
    if (!issue.isEmpty())
        return {issue};
    auto errors{levelIssues(graph, registry, {}, {})};
    int steps{0};
    for (auto nodeValue : graph["nodes"].toArray())
    {
        const auto node{nodeValue.toObject()};
        const auto component{node["component"].toObject()};
        if (!isInstance(node) || !componentIssue(component).isEmpty())
        {
            ++steps;
            continue;
        }
        QSet<QString> open;
        for (auto input : component["inputs"].toArray())
            open.insert(nodeId(input.toObject()) + "/" + port(input.toObject()));
        // Validate the component body with this instance's exposed control overrides applied.
        auto body{component["graph"].toObject()};
        auto bodyNodes{body["nodes"].toArray()};
        for (int i{0}; i < bodyNodes.size(); ++i)
        {
            auto inner{bodyNodes[i].toObject()};
            inner["params"] = detail::controlled(component, inner, node["params"].toObject());
            bodyNodes[i] = inner;
        }
        body["nodes"] = bodyNodes;
        steps += bodyNodes.size();
        errors += levelIssues(body, registry, open, node["id"].toString() + " / ");
    }
    for (auto issueValue : flattened(graph)["issues"].toArray())
        errors << issueValue.toString();
    if (steps > 1024)
        errors << QString("The graph runs %1 steps; at most 1024 are supported.").arg(steps);
    errors.removeDuplicates();
    return errors;
}
} // namespace smartflow
