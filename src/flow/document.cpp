#include "document.h"
#include <smartflow/graph.h>
#include <smartflow/registry.h>
#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace smartflow
{
void detail::fail(const QString& message)
{
    throw std::runtime_error(message.toStdString());
}

using detail::fail;

Object ref(QString id, int version)
{
    return {{"id", id}, {"version", version}};
}

Object endpoint(QString node, QString port)
{
    return {{"node", node}, {"port", port}};
}

static QString key(Object reference)
{
    return reference["id"].toString() + "@" + QString::number(reference["version"].toInt());
}

void Registry::add(Step step)
{
    auto contractKey{key(step.descriptor)};
    if (entries.contains(contractKey))
        fail("Duplicate contract " + contractKey);
    if (step.descriptor["id"] == "smartflow.component")
        fail("The contract ID smartflow.component is reserved for component instances.");
    entries.insert(contractKey, std::move(step));
}

const Step* Registry::step(Object reference) const
{
    auto entry{entries.constFind(key(reference))};
    return entry == entries.cend() ? nullptr : &entry.value();
}

const Implementation* Registry::algorithm(const Step* step, Object reference) const
{
    if (step)
        for (auto& algorithm : step->algorithms)
            if (key(algorithm.descriptor) == key(reference))
                return &algorithm;
    return nullptr;
}

Object defaults(const Object& algorithm)
{
    Object defaultValues;
    Object fields{algorithm["parameters"].toObject()};
    for (auto field{fields.begin()}; field != fields.end(); ++field)
        defaultValues[field.key()] = field.value().toObject()["default"];
    return defaultValues;
}

Object findNode(const Object& graph, QString id)
{
    for (auto nodeValue : graph["nodes"].toArray())
        if (nodeValue.toObject()["id"] == id)
            return nodeValue.toObject();
    return {};
}

bool detail::identifier(const QJsonValue& value)
{
    static QRegularExpression pattern{"^[a-zA-Z0-9][a-zA-Z0-9_.-]{0,79}$"};
    return value.isString() && pattern.match(value.toString()).hasMatch();
}

using detail::identifier;

static bool versioned(Object reference)
{
    return identifier(reference["id"]) && reference["version"].toInteger() > 0;
}

static bool boundedJson(QJsonValue value, int depth = 0)
{
    if (depth > 8)
        return false;
    if (value.isObject())
    {
        auto obj{value.toObject()};
        if (obj.size() > 64)
            return false;
        for (auto val : obj)
            if (!boundedJson(val, depth + 1))
                return false;
    }
    if (value.isArray())
    {
        auto arr{value.toArray()};
        if (arr.size() > 64)
            return false;
        for (auto val : arr)
            if (!boundedJson(val, depth + 1))
                return false;
    }
    return true;
}

QString structureIssue(const Object& graph)
{
    // Check document shape and bounds without requiring its operations to be registered.
    if (graph["schemaVersion"] != 1 || !identifier(graph["id"]))
        return "Expected a version-1 graph with a valid ID.";
    auto nodes{graph["nodes"].toArray()};
    auto edges{graph["edges"].toArray()};
    if (nodes.isEmpty() || nodes.size() > 64 || !graph["edges"].isArray() || edges.size() > 256)
        return "A graph needs 1–64 nodes and at most 256 edges.";
    for (auto nodeValue : nodes)
    {
        auto node{nodeValue.toObject()};
        if (!identifier(node["id"]) || !versioned(node["contract"].toObject()) ||
            !versioned(node["algorithm"].toObject()) || !node["params"].isObject() || !boundedJson(node["params"]))
            return "Invalid node identity, version or parameters.";
    }
    for (auto edgeValue : edges)
        for (auto endpointName : {"from", "to"})
        {
            auto endpoint{edgeValue.toObject()[endpointName].toObject()};
            if (!identifier(endpoint["node"]) || !identifier(endpoint["port"]))
                return "Invalid connection endpoint.";
        }
    return {};
}

Object workspaceFor(Object graph)
{
    QString issue{structureIssue(graph)};
    if (!issue.isEmpty())
        fail(issue);
    Object positions;
    int i{0};
    for (auto nodeValue : graph["nodes"].toArray())
    {
        positions[nodeValue.toObject()["id"].toString()] = Object{{"x", 16 + (i % 4) * 226}, {"y", 20 + (i / 4) * 250}};
        ++i;
    }
    return {{"workspaceVersion", 1},
            {"graph", graph},
            {"positions", positions},
            {"selection", graph["nodes"].toArray().first().toObject()["id"]},
            {"viewport", Object{{"x", 8}, {"y", 12}, {"scale", .75}}},
            {"panels", Array{"graph", "viewer", "gantt", "inspector"}},
            {"column", 56},
            {"row", 63}};
}

Object readWorkspace(Object workspace, bool imported)
{
    if (!workspace.contains("workspaceVersion"))
        return workspaceFor(workspace);
    if (workspace["workspaceVersion"] != 1)
        fail("Unsupported workspace version.");
    // Start from graph defaults, then restore valid view state and bound imported coordinates.
    auto normalized{workspaceFor(workspace["graph"].toObject())};
    auto positions{normalized["positions"].toObject()};
    auto coordinate{[imported](QJsonValue value, int limit)
                    {
                        double coordinateValue{value.toDouble()};
                        return imported ? qBound(-double(limit), coordinateValue, double(limit)) : coordinateValue;
                    }};
    for (auto positionIt{positions.begin()}; positionIt != positions.end(); ++positionIt)
    {
        auto position{workspace["positions"].toObject()[positionIt.key()].toObject()};
        if (position["x"].isDouble() && position["y"].isDouble())
            positionIt.value() =
                Object{{"x", coordinate(position["x"], 10000)}, {"y", coordinate(position["y"], 10000)}};
    }
    normalized["positions"] = positions;
    auto view{workspace["viewport"].toObject()};
    if (view["x"].isDouble() && view["y"].isDouble() && view["scale"].isDouble())
        normalized["viewport"] = Object{{"x", coordinate(view["x"], 20000)},
                                        {"y", coordinate(view["y"], 20000)},
                                        {"scale", qBound(.25, view["scale"].toDouble(), 2.)}};
    auto panels{workspace["panels"].toArray()};
    QSet<QString> seen;
    QStringList allowed{"graph", "viewer", "gantt", "inspector", "results"};
    for (auto panel : panels)
        if (allowed.contains(panel.toString()))
            seen.insert(panel.toString());
    if (!panels.isEmpty() && seen.size() == panels.size())
        normalized["panels"] = panels;
    panels = normalized["panels"].toArray();
    if (workspace["layout"] == "results" && !panels.contains("results"))
    {
        panels.append("results");
        normalized["panels"] = panels;
    }
    if (workspace["column"].isDouble())
        normalized["column"] = qBound(27., workspace["column"].toDouble(), 73.);
    if (workspace["row"].isDouble())
        normalized["row"] = qBound(30., workspace["row"].toDouble(), 75.);
    if (workspace["selection"].isNull() || positions.contains(workspace["selection"].toString()))
        normalized["selection"] = workspace["selection"];
    return normalized;
}

Object readFile(const QString& path)
{
    QFile file{path};
    if (!file.open(QIODevice::ReadOnly))
        fail(file.errorString());
    if (file.size() > 16 * 1024 * 1024) // a project holds up to 64 graphs
        fail("Choose a JSON file under 16 MB.");
    QJsonParseError err;
    auto doc{QJsonDocument::fromJson(file.readAll(), &err)};
    if (!doc.isObject())
        fail("Unreadable JSON document: " + err.errorString());
    return doc.object();
}

void writeFile(const QString& path, const Object& data)
{
    // Commit the replacement only after the complete JSON document has been written.
    QSaveFile file{path};
    auto bytes{QJsonDocument(data).toJson()};
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        fail(file.errorString());
}

Document::Document(Object input, bool imported) : workspaceData{readWorkspace(std::move(input), imported)} {}

Object Document::workspace() const
{
    return workspaceData;
}

Object Document::graph() const
{
    return workspaceData.value("graph").toObject();
}

QStringList Document::issues(const Registry& registry) const
{
    return validate(graph(), registry);
}

void Document::replace(Object input, bool imported)
{
    auto next{readWorkspace(std::move(input), imported)};
    workspaceData = std::move(next);
}
} // namespace smartflow
