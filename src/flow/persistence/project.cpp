#include "project.h"
#include "componentLibrary.h"
#include "../graphData.h"
#include "../graphTypes.h"
#include "../internal.h"
#include <QSet>
#include <utility>

namespace smartflow
{
using detail::fail;
using detail::identifier;
using detail::VersionedReference;

QStringList graphIds(const Object& project)
{
    QStringList ids;
    for (auto graph : project["graphs"].toArray())
        ids << graph.toObject()["id"].toString();
    return ids;
}

QString activeGraph(const Object& project)
{
    QStringList ids{graphIds(project)};
    auto id{project["workspace"].toObject()["active"].toString()};
    return ids.contains(id) ? id : ids.value(0);
}

Object withActiveGraph(Object project, QString graphId)
{
    if (!graphIds(project).contains(graphId))
        fail("The project has no graph " + graphId + ".");
    auto state{project["workspace"].toObject()};
    state["active"] = graphId;
    project["workspace"] = state;
    return project;
}

QString projectIssue(const Object& project)
{
    if (project["projectVersion"] != 1 || !identifier(project["id"]))
        return "Expected a version-1 project with a valid ID.";
    auto graphs{project["graphs"].toArray()};
    if (graphs.isEmpty() || graphs.size() > 64)
        return "A project needs 1–64 graphs.";
    QSet<QString> seen;
    for (auto graph : graphs)
    {
        QString issue{structureIssue(graph.toObject())};
        if (!issue.isEmpty())
            return issue;
        auto id{graph.toObject()["id"].toString()};
        if (seen.contains(id))
            return "Duplicate graph ID " + id + ".";
        seen.insert(id);
    }
    auto state{project["workspace"].toObject()};
    bool views{!state.contains("graphs") || state["graphs"].isObject()};
    for (auto view : state["graphs"].toObject())
        views &= view.isObject();
    if ((project.contains("components") && !project["components"].isArray()) ||
        (project.contains("workspace") && !project["workspace"].isObject()) || !views)
        return "Invalid project components or workspace.";
    return {};
}

// The version-1 workspace stored for one graph, before readWorkspace fills its defaults.
static Object storedView(const Object& project, const QJsonValue& graph)
{
    auto state{project["workspace"].toObject()};
    auto view{state["graphs"].toObject()[graph.toObject()["id"].toString()].toObject()};
    Object workspace{{"workspaceVersion", 1}, {"graph", graph}};
    for (auto key : {"positions", "selection", "viewport"})
        if (view.contains(key))
            workspace[key] = view[key];
    // A graph without stored view state opens like a bare graph, with its first node selected.
    if (!view.contains("selection"))
        workspace["selection"] = graph.toObject()["nodes"].toArray().first().toObject()["id"];
    for (auto key : {"panels", "column", "row"})
        if (state.contains(key))
            workspace[key] = state[key];
    return workspace;
}

// The stored view of a graph, the active one when graphId is empty. Throws for an unknown graph.
static Object storedView(const Object& project, QString graphId)
{
    if (graphId.isEmpty())
        graphId = activeGraph(project);
    for (auto graph : project["graphs"].toArray())
        if (graph.toObject()["id"] == graphId)
            return storedView(project, graph);
    fail("The project has no graph " + graphId + ".");
    return {};
}

Object workspaceOf(const Object& project, QString graphId)
{
    return readWorkspace(storedView(project, std::move(graphId)), false);
}

Object withWorkspace(Object project, const Object& workspace)
{
    auto graph{workspace["graph"].toObject()};
    QString issue{structureIssue(graph)};
    if (!issue.isEmpty())
        fail(issue);
    QStringList ids{graphIds(project)};
    auto id{graph["id"].toString()};
    QString active{activeGraph(project)};
    if (id != active && ids.contains(id))
        fail("The project already has a graph with the ID " + id + ".");
    auto graphs{project["graphs"].toArray()};
    if (ids.isEmpty())
        graphs.append(graph);
    else
        graphs[ids.indexOf(active)] = graph;
    project["graphs"] = graphs;
    auto state{project["workspace"].toObject()};
    auto views{state["graphs"].toObject()};
    // A replacement graph with another ID takes over the slot, including its unknown view keys.
    auto view{views[active].toObject()};
    views.remove(active);
    for (auto key : {"positions", "selection", "viewport"})
        view[key] = workspace[key];
    views[id] = view;
    state["graphs"] = views;
    state["active"] = id;
    for (auto key : {"panels", "column", "row"})
        state[key] = workspace[key];
    project["workspace"] = state;
    return project;
}

Object readProject(Object input, bool imported)
{
    // Wrap legacy graph or workspace input in a project before normalizing its view state.
    if (!input.contains("projectVersion"))
    {
        Object workspace{readWorkspace(input, imported)};
        return withWorkspace({{"projectVersion", 1},
                              {"id", workspace["graph"].toObject()["id"]},
                              {"graphs", Array{}},
                              {"components", Array{}}},
                             workspace);
    }
    if (input["projectVersion"] != 1)
        fail("Unsupported project version.");
    QString issue{projectIssue(input)};
    if (!issue.isEmpty())
        fail(issue);
    // Update known workspace fields while retaining other keys in the project and graph views.
    auto state{input["workspace"].toObject()};
    auto views{state["graphs"].toObject()};
    Object clean;
    for (auto graph : input["graphs"].toArray())
    {
        auto id{graph.toObject()["id"].toString()};
        clean = readWorkspace(storedView(input, graph), imported);
        auto view{views[id].toObject()};
        for (auto key : {"positions", "selection", "viewport"})
            view[key] = clean[key];
        views[id] = view;
    }
    state["graphs"] = views;
    state["active"] = activeGraph(input);
    for (auto key : {"panels", "column", "row"})
        state[key] = clean[key];
    input["workspace"] = state;
    return input;
}

Object withComponent(Object project, const Object& component)
{
    QString issue{componentIssue(component)};
    if (!issue.isEmpty())
        fail(issue);
    const VersionedReference wanted{VersionedReference::fromJson(component)};
    auto list{project["components"].toArray()};
    for (auto componentValue : list)
    {
        const auto existing{componentValue.toObject()};
        const VersionedReference reference{VersionedReference::fromJson(existing)};
        if (reference.id != wanted.id || reference.version != wanted.version)
            continue;
        if (existing == component)
            return project;
        fail(QString("The project already has a different component %1 version %2.")
                 .arg(reference.id)
                 .arg(reference.version));
    }
    list.append(component);
    project["components"] = list;
    return project;
}

Object withoutComponent(Object project, QString id, int version)
{
    return withoutComponentVersion(std::move(project), std::move(id), version);
}

Object withoutComponentVersion(Object project, QString id, qint64 version)
{
    return detail::withoutComponentVersion(std::move(project), id, version);
}

Object withGraph(Object project, const Object& graph)
{
    QString issue{structureIssue(graph)};
    if (!issue.isEmpty())
        fail(issue);
    auto graphs{project["graphs"].toArray()};
    if (graphIds(project).contains(graph["id"].toString()))
        fail("The project already has a graph with the ID " + graph["id"].toString() + ".");
    if (graphs.size() >= 64)
        fail("A project holds at most 64 graphs.");
    graphs.append(graph);
    project["graphs"] = graphs;
    return withActiveGraph(project, graph["id"].toString());
}

Object withoutGraph(Object project, QString graphId)
{
    QStringList ids{graphIds(project)};
    if (!ids.contains(graphId))
        fail("The project has no graph " + graphId + ".");
    if (ids.size() == 1)
        fail("A project keeps at least one graph.");
    QString active{activeGraph(project)};
    auto graphs{project["graphs"].toArray()};
    graphs.removeAt(ids.indexOf(graphId));
    ids.removeAll(graphId);
    project["graphs"] = graphs;
    auto state{project["workspace"].toObject()};
    auto views{state["graphs"].toObject()};
    views.remove(graphId);
    state["graphs"] = views;
    state["active"] = active == graphId ? ids.first() : active;
    project["workspace"] = state;
    return project;
}

QJsonValue viewValue(const Object& project, QString key, QString graphId)
{
    if (graphId.isEmpty())
        graphId = activeGraph(project);
    return project["workspace"].toObject()["graphs"].toObject()[graphId].toObject().value(key);
}

Object withViewValue(Object project, QString key, QJsonValue value, QString graphId)
{
    if (graphId.isEmpty())
        graphId = activeGraph(project);
    if (!graphIds(project).contains(graphId))
        fail("The project has no graph " + graphId + ".");
    if (QStringList({"positions", "selection", "viewport"}).contains(key) || key.isEmpty())
        fail(key + " belongs to the graph's workspace view.");
    auto state{project["workspace"].toObject()};
    auto views{state["graphs"].toObject()};
    auto view{views[graphId].toObject()};
    if (value.isUndefined())
        view.remove(key);
    else
        view[key] = value;
    views[graphId] = view;
    state["graphs"] = views;
    project["workspace"] = state;
    return project;
}

Project::Project(Object input, bool imported) : projectData{readProject(std::move(input), imported)} {}

Object Project::data() const
{
    return projectData;
}

QStringList Project::graphIds() const
{
    return smartflow::graphIds(projectData);
}

QString Project::activeGraph() const
{
    return smartflow::activeGraph(projectData);
}

WorkspaceData Project::workspaceData(QString graphId) const
{
    // WorkspaceData normalizes the stored view once, as workspaceOf does.
    return WorkspaceData{storedView(projectData, std::move(graphId)), false};
}

void Project::replace(Object input, bool imported)
{
    Object next{readProject(std::move(input), imported)};
    projectData = std::move(next);
}

void Project::setActiveGraph(QString graphId)
{
    Object next{withActiveGraph(projectData, std::move(graphId))};
    projectData = std::move(next);
}

void Project::setWorkspaceData(const WorkspaceData& savedWorkspace)
{
    Object next{withWorkspace(projectData, savedWorkspace.workspace())};
    projectData = std::move(next);
}

void Project::addComponent(const Component& component)
{
    Object next{withComponent(projectData, component.definition())};
    projectData = std::move(next);
}

void Project::removeComponent(QString id, int version)
{
    removeComponentVersion(std::move(id), version);
}

void Project::removeComponentVersion(QString id, qint64 version)
{
    projectData = withoutComponentVersion(projectData, std::move(id), version);
}

void Project::addGraph(const Object& graph)
{
    Object next{withGraph(projectData, graph)};
    projectData = std::move(next);
}

void Project::removeGraph(QString graphId)
{
    Object next{withoutGraph(projectData, std::move(graphId))};
    projectData = std::move(next);
}
} // namespace smartflow
