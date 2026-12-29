#include "workspaceData.h"
#include "../componentStorage.h"
#include "../graphView.h"
#include "../internal.h"
#include "jsonFile.h"
#include "projectView.h"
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
namespace view_keys = detail::project_view;

Object workspaceFor(Object graph)
{
    QString issue{GraphView::shapeIssue(graph)};
    if (!issue.isEmpty())
        fail(issue);
    const GraphView view{graphFromFile(std::move(graph))};
    issue = view.structureIssue();
    if (!issue.isEmpty())
        fail(issue);
    Object positions;
    int i{0};
    for (const NodeView& node : view.nodes())
    {
        positions[node.id().value] = Object{{"x", view_keys::gridX + (i % view_keys::columns) * view_keys::spacingX},
                                            {"y", view_keys::gridY + (i / view_keys::columns) * view_keys::spacingY}};
        ++i;
    }
    return {{"workspaceVersion", 1},
            {"graph", view.json()},
            {view_keys::positionsKey, positions},
            {view_keys::selectionKey, view.nodes().first().id().value},
            {view_keys::viewportKey,
             Object{{"x", view_keys::viewX}, {"y", view_keys::viewY}, {"scale", view_keys::defaultZoom}}},
            {view_keys::panelsKey,
             Array{view_keys::graphPanel, view_keys::viewerPanel, view_keys::ganttPanel, view_keys::inspectorPanel}},
            {view_keys::columnKey, view_keys::defaultColumn},
            {view_keys::rowKey, view_keys::defaultRow}};
}

Object readWorkspace(Object workspace, bool imported)
{
    if (!workspace.contains("workspaceVersion"))
        return workspaceFor(workspace);
    if (workspace["workspaceVersion"] != 1)
        fail("Unsupported workspace version.");
    // Start from graph defaults, then restore valid view state and bound imported coordinates.
    Object normalized{workspaceFor(workspace["graph"].toObject())};
    auto positions{normalized[view_keys::positionsKey].toObject()};
    const auto savedPositions{workspace[view_keys::positionsKey].toObject()};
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
            position["x"] = coordinate(position["x"], view_keys::positionLimit);
            position["y"] = coordinate(position["y"], view_keys::positionLimit);
        }
        else
        {
            const auto defaults{positionIt.value().toObject()};
            position["x"] = defaults.value("x");
            position["y"] = defaults.value("y");
        }
        positionIt.value() = position;
    }
    normalized[view_keys::positionsKey] = positions;
    auto view{workspace[view_keys::viewportKey].toObject()};
    if (view["x"].isDouble() && view["y"].isDouble() && view["scale"].isDouble())
    {
        view["x"] = coordinate(view["x"], view_keys::viewportLimit);
        view["y"] = coordinate(view["y"], view_keys::viewportLimit);
        view["scale"] = qBound(view_keys::minZoom, view["scale"].toDouble(), view_keys::maxZoom);
    }
    else
    {
        const auto defaults{normalized[view_keys::viewportKey].toObject()};
        for (auto key : {"x", "y", "scale"})
            view[key] = defaults.value(key);
    }
    normalized[view_keys::viewportKey] = view;
    auto panels = workspace[view_keys::panelsKey].toArray();
    QSet<QString> seen;
    const QStringList allowed{view_keys::graphPanel, view_keys::viewerPanel, view_keys::ganttPanel,
                              view_keys::inspectorPanel};
    for (auto panel : panels)
        if (allowed.contains(panel.toString()))
            seen.insert(panel.toString());
    if (!panels.isEmpty() && seen.size() == panels.size())
        normalized[view_keys::panelsKey] = panels;
    if (workspace[view_keys::columnKey].isDouble())
        normalized[view_keys::columnKey] =
            qBound(view_keys::minColumn, workspace[view_keys::columnKey].toDouble(), view_keys::maxColumn);
    if (workspace[view_keys::rowKey].isDouble())
        normalized[view_keys::rowKey] =
            qBound(view_keys::minRow, workspace[view_keys::rowKey].toDouble(), view_keys::maxRow);
    if (workspace[view_keys::selectionKey].isNull() ||
        positions.contains(workspace[view_keys::selectionKey].toString()))
        normalized[view_keys::selectionKey] = workspace[view_keys::selectionKey];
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
