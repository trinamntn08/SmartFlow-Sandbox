#include "workspaceData.h"
#include "../graphView.h"
#include "../internal.h"
#include "jsonFile.h"
#include "../validation.h"
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>
#include <utility>

namespace smartflow
{
using detail::fail;
using detail::GraphView;
using detail::maxJsonFileBytes;
using detail::NodeView;

Object workspaceFor(Object graph)
{
    QString issue{GraphView::shapeIssue(graph)};
    if (!issue.isEmpty())
        fail(issue);
    const GraphView view{graph};
    issue = view.structureIssue();
    if (!issue.isEmpty())
        fail(issue);
    Object positions;
    int i{0};
    for (const NodeView& node : view.nodes())
    {
        positions[node.id().value] = Object{{"x", 16 + (i % 4) * 226}, {"y", 20 + (i / 4) * 250}};
        ++i;
    }
    return {{"workspaceVersion", 1},
            {"graph", view.json()},
            {"positions", positions},
            {"selection", view.nodes().first().id().value},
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
    Object normalized{workspaceFor(workspace["graph"].toObject())};
    auto positions{normalized["positions"].toObject()};
    const auto savedPositions{workspace["positions"].toObject()};
    auto coordinate{[imported](QJsonValue value, int limit)
                    {
                        double coordinateValue{value.toDouble()};
                        return imported ? qBound(-double(limit), coordinateValue, double(limit)) : coordinateValue;
                    }};
    for (auto positionIt{positions.begin()}; positionIt != positions.end(); ++positionIt)
    {
        auto position{savedPositions.value(positionIt.key()).toObject()};
        if (position["x"].isDouble() && position["y"].isDouble())
        {
            position["x"] = coordinate(position["x"], 10000);
            position["y"] = coordinate(position["y"], 10000);
        }
        else
        {
            const auto defaults{positionIt.value().toObject()};
            position["x"] = defaults.value("x");
            position["y"] = defaults.value("y");
        }
        positionIt.value() = position;
    }
    normalized["positions"] = positions;
    auto view{workspace["viewport"].toObject()};
    if (view["x"].isDouble() && view["y"].isDouble() && view["scale"].isDouble())
    {
        view["x"] = coordinate(view["x"], 20000);
        view["y"] = coordinate(view["y"], 20000);
        view["scale"] = qBound(.25, view["scale"].toDouble(), 2.);
    }
    else
    {
        const auto defaults{normalized["viewport"].toObject()};
        for (auto key : {"x", "y", "scale"})
            view[key] = defaults.value(key);
    }
    normalized["viewport"] = view;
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
    return detail::parseJsonObject(detail::readJsonBytes(path));
}

void writeFile(const QString& path, const Object& data)
{
    const QJsonDocument document{data};
    QByteArray bytes{document.toJson()};
    if (bytes.size() > maxJsonFileBytes)
        bytes = document.toJson(QJsonDocument::Compact);
    if (bytes.size() > maxJsonFileBytes)
        fail("JSON file exceeds the 16 MiB limit.");

    // Commit the replacement only after the complete JSON object has been written.
    QSaveFile file{path};
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        fail(file.errorString());
}

WorkspaceData::WorkspaceData(Object input, bool imported) : workspaceData{readWorkspace(std::move(input), imported)} {}

Object WorkspaceData::workspace() const
{
    return workspaceData;
}

Object WorkspaceData::graph() const
{
    return workspaceData.value("graph").toObject();
}

QStringList WorkspaceData::issues(const Registry& registry) const
{
    return validate(graph(), registry);
}

void WorkspaceData::replace(Object input, bool imported)
{
    Object next{readWorkspace(std::move(input), imported)};
    workspaceData = std::move(next);
}
} // namespace smartflow
