#include "validation.h"
#include <QSet>

namespace smartflow
{
static QString nodeId(Object e)
{
    return e["node"].toString();
}

static QString port(Object e)
{
    return e["port"].toString();
}

static QString label(Object r)
{
    return r["id"].toString() + "@" + QString::number(r["version"].toInt());
}

Object outputsOf(const Object& contract)
{
    auto ports = contract["outputs"].toObject(), single = contract["output"].toObject();
    if (single["port"].isString())
        ports[single["port"].toString()] = single["schema"];
    return ports;
}

QString wireIssue(const Object& graph, const Registry& reg, Object from, Object to)
{
    const auto src = contractOf(reg, findNode(graph, nodeId(from)));
    const auto dst = contractOf(reg, findNode(graph, nodeId(to)));
    auto output = outputsOf(src).value(port(from));
    auto input = dst["inputs"].toObject().value(port(to));
    if (!input.isString() || output != input)
        return QString("%1.%2 is incompatible with %3.%4. Choose matching port types.")
            .arg(nodeId(from), port(from), nodeId(to), port(to));
    QStringList pending{nodeId(to)};
    QSet<QString> seen;
    while (!pending.isEmpty())
    {
        auto id = pending.takeLast();
        if (id == nodeId(from))
            return "This connection would form a cycle through " + id + ".";
        if (seen.contains(id))
            continue;
        seen.insert(id);
        for (auto v : graph["edges"].toArray())
        {
            auto e = v.toObject();
            if (nodeId(e["from"].toObject()) == id)
                pending.append(nodeId(e["to"].toObject()));
        }
    }
    return {};
}

// The issues of one level: the graph itself, or the body of a component, whose exposed inputs are open.
static QStringList levelIssues(const Object& g, const Registry& reg, const QSet<QString>& open, const QString& scope)
{
    QStringList errors;
    QSet<QString> ids, connected;
    for (auto v : g["edges"].toArray())
    {
        auto e = v.toObject(), to = e["to"].toObject();
        QString dest = nodeId(to) + "/" + port(to);
        if (connected.contains(dest))
            errors << "Multiple connections into " + scope + dest;
        connected.insert(dest);
        auto error = wireIssue(g, reg, e["from"].toObject(), to);
        if (!error.isEmpty())
            errors << scope + error;
    }
    for (auto v : g["nodes"].toArray())
    {
        const auto n = v.toObject(), contract = n["contract"].toObject(), alg = n["algorithm"].toObject();
        auto id = n["id"].toString();
        if (ids.contains(id))
            errors << "Duplicate node ID " + scope + id;
        ids.insert(id);
        if (isInstance(n))
        {
            const auto component = n["component"].toObject();
            auto issue = componentIssue(component);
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
            if (alg["id"] != component["id"] || alg["version"] != component["version"])
            {
                errors.prepend(scope + id + ": component algorithm does not match its embedded definition.");
                continue;
            }
            for (QString section : {"inputs", "outputs", "controls"})
                for (auto v : component[section].toArray())
                {
                    const auto e = v.toObject();
                    const auto inner = findNode(component["graph"].toObject(), e["node"].toString());
                    const auto descriptor = section == "controls" ? algorithmOf(reg, inner) : contractOf(reg, inner);
                    if (descriptor.isEmpty())
                        continue; // the body check reports the missing registration
                    const auto fields = section == "controls" ? descriptor["parameters"].toObject()
                                        : section == "inputs" ? descriptor["inputs"].toObject()
                                                              : outputsOf(descriptor);
                    const auto member = section == "controls" ? "param" : "port";
                    if (!fields.contains(e[member].toString()))
                        errors << scope + id + ": component " + section + " " + e["id"].toString() +
                                      " refers to missing " + e["node"].toString() + "." + e[member].toString() + ".";
                }
        }
        else
        {
            auto* s = reg.step(contract);
            auto* a = reg.algorithm(s, alg);
            if (!s)
            {
                errors.prepend(scope + id + ": missing contract " + label(contract));
                continue;
            }
            if (!a || !a->invoke)
            {
                errors.prepend(scope + id + ": missing algorithm " + label(alg));
                continue;
            }
        }
        const auto descriptor = contractOf(reg, n);
        for (auto name : descriptor["inputs"].toObject().keys())
            if (!connected.contains(id + "/" + name) && !open.contains(id + "/" + name) &&
                !descriptor["optional"].toArray().contains(name))
                errors << scope + id + ": connect input " + name + ".";
        const auto fields = algorithmOf(reg, n)["parameters"].toObject(), params = n["params"].toObject();
        for (auto name : fields.keys())
        {
            auto f = fields[name].toObject();
            auto d = f["default"];
            QJsonValue value = params.contains(name) ? params.value(name) : QJsonValue(d);
            if (value.type() != d.type() ||
                (value.isDouble() && ((f.contains("min") && value.toDouble() < f["min"].toDouble()) ||
                                      (f.contains("max") && value.toDouble() > f["max"].toDouble()))))
                errors << scope + id + ": invalid " + name + ".";
        }
    }
    return errors;
}

// An instance counts as one node of its graph, so a connection may not loop through it. Its body is
// checked like a graph of its own, and the steps of all instances share the run with the graph's own.
QStringList validate(const Object& g, const Registry& reg)
{
    auto issue = structureIssue(g);
    if (!issue.isEmpty())
        return {issue};
    auto errors = levelIssues(g, reg, {}, {});
    int steps = 0;
    for (auto v : g["nodes"].toArray())
    {
        const auto n = v.toObject(), c = n["component"].toObject();
        if (!isInstance(n) || !componentIssue(c).isEmpty())
        {
            ++steps;
            continue;
        }
        QSet<QString> open;
        for (auto input : c["inputs"].toArray())
            open.insert(nodeId(input.toObject()) + "/" + port(input.toObject()));
        auto body = c["graph"].toObject();
        auto bodyNodes = body["nodes"].toArray();
        for (int i = 0; i < bodyNodes.size(); ++i)
        {
            auto inner = bodyNodes[i].toObject();
            inner["params"] = detail::controlled(c, inner, n["params"].toObject());
            bodyNodes[i] = inner;
        }
        body["nodes"] = bodyNodes;
        steps += bodyNodes.size();
        errors += levelIssues(body, reg, open, n["id"].toString() + " / ");
    }
    for (auto v : flattened(g)["issues"].toArray())
        errors << v.toString();
    if (steps > 1024)
        errors << QString("The graph runs %1 steps; at most 1024 are supported.").arg(steps);
    errors.removeDuplicates();
    return errors;
}
} // namespace smartflow
