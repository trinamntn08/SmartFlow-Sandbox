#include "project.h"
#include "componentLibrary.h"
#include "projectView.h"
#include "../componentDefinition.h"
#include "../componentStorage.h"
#include "../componentStorageInternal.h"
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
namespace view_keys = detail::project_view;

static bool supportedProjectVersion(const QJsonValue& value)
{
    return value == 1 || value == projectFileVersion;
}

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
    if (!supportedProjectVersion(project["projectVersion"]))
        return "Unsupported project version.";
    if (!identifier(project["id"]))
        return "Expected a project with a valid ID.";
    auto graphs{project["graphs"].toArray()};
    if (graphs.isEmpty() || graphs.size() > projectGraphLimit)
        return QString("A project needs 1–%1 graphs.").arg(projectGraphLimit);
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
    for (const QJsonValue definition : project["components"].toArray())
    {
        const QString issue{detail::oldComponentGraphIssue(definition.toObject())};
        if (!issue.isEmpty())
            return issue;
    }
    return {};
}

Object detail::storedWorkspace(const Object& project, const QJsonValue& graph)
{
    auto state{project["workspace"].toObject()};
    auto view{state["graphs"].toObject()[graph.toObject()["id"].toString()].toObject()};
    Object workspace{{"workspaceVersion", 1}, {"graph", graph}};
    for (const char* key : {view_keys::positionsKey, view_keys::selectionKey, view_keys::viewportKey})
        if (view.contains(key))
            workspace[key] = view[key];
    // A graph without stored view state opens like a bare graph, with its first node selected.
    if (!view.contains(view_keys::selectionKey))
        workspace[view_keys::selectionKey] = graph.toObject()["nodes"].toArray().first().toObject()["id"];
    for (const char* key : {view_keys::panelsKey, view_keys::columnKey, view_keys::rowKey})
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
        {
            const Object local{graphFromFile(graph.toObject())};
            const Object hydrated{detail::embedProjectComponents(local, project["components"].toArray(), true)};
            return detail::storedWorkspace(project, hydrated);
        }
    fail("The project has no graph " + graphId + ".");
    return {};
}

Object workspaceOf(const Object& project, QString graphId)
{
    return readWorkspace(storedView(project, std::move(graphId)), false);
}

Object withWorkspace(Object project, const Object& workspace)
{
    return detail::withWorkspaceNotices(std::move(project), workspace, nullptr);
}

Object detail::withWorkspaceNotices(Object project, const Object& workspace, QStringList* notices)
{
    const auto graph{workspace["graph"].toObject()};
    QString issue{structureIssue(graph)};
    if (!issue.isEmpty())
        fail(issue);
    QStringList ids{graphIds(project)};
    auto id{graph["id"].toString()};
    QString active{activeGraph(project)};
    if (id != active && ids.contains(id))
        fail("The project already has a graph with the ID " + id + ".");
    auto graphs{project["graphs"].toArray()};
    const bool graphChanged{ids.isEmpty() || graphs.at(ids.indexOf(active)) != graph};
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
    for (const char* key : {view_keys::positionsKey, view_keys::selectionKey, view_keys::viewportKey})
        view[key] = workspace[key];
    views[id] = view;
    state["graphs"] = views;
    state["active"] = id;
    for (const char* key : {view_keys::panelsKey, view_keys::columnKey, view_keys::rowKey})
        state[key] = workspace[key];
    project["workspace"] = state;
    if (graphChanged)
        return detail::joinProjectComponents(std::move(project), notices);
    return project;
}

Object readProject(Object input, bool imported)
{
    return detail::readProjectWithNotices(std::move(input), imported, nullptr);
}

Object detail::readProjectWithNotices(Object input, bool imported, QStringList* notices)
{
    // Wrap legacy graph or workspace input in a project before normalizing its view state.
    if (!input.contains("projectVersion"))
    {
        Object workspace{readWorkspace(input, imported)};
        return withWorkspaceNotices({{"projectVersion", projectFileVersion},
                                     {"id", workspace["graph"].toObject()["id"]},
                                     {"graphs", Array{}},
                                     {"components", Array{}}},
                                    workspace, notices);
    }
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
        clean = readWorkspace(detail::storedWorkspace(input, graph), imported);
        auto view{views[id].toObject()};
        for (const char* key : {view_keys::positionsKey, view_keys::selectionKey, view_keys::viewportKey})
            view[key] = clean[key];
        views[id] = view;
    }
    state["graphs"] = views;
    state["active"] = activeGraph(input);
    for (const char* key : {view_keys::panelsKey, view_keys::columnKey, view_keys::rowKey})
        state[key] = clean[key];
    input["workspace"] = state;
    input["projectVersion"] = projectFileVersion;
    return detail::joinProjectComponents(std::move(input), notices);
}

Object projectForFile(const Object& project)
{
    const QString issue{projectIssue(project)};
    if (!issue.isEmpty())
        fail(issue);
    Object saved{detail::joinProjectComponents(project)};
    saved["projectVersion"] = projectFileVersion;
    Array graphs;
    for (const QJsonValue graph : saved["graphs"].toArray())
        graphs.append(detail::graphWithComponentReferences(graph.toObject()));
    saved["graphs"] = graphs;
    return saved;
}

Object withComponent(Object project, const Object& component)
{
    return detail::addProjectComponent(std::move(project), component);
}

QStringList graphsUsingComponent(const Object& project, QString id, qint64 version)
{
    QStringList used;
    const VersionedReference wanted{std::move(id), version};
    for (const QJsonValue graphValue : project["graphs"].toArray())
    {
        const auto graph{graphValue.toObject()};
        for (const QJsonValue nodeValue : graph["nodes"].toArray())
        {
            const auto node{nodeValue.toObject()};
            if (isInstance(node) && VersionedReference::fromJson(node["algorithm"].toObject()) == wanted)
            {
                used.append(graph["id"].toString());
                break;
            }
        }
    }
    return used;
}

Object withoutComponent(Object project, QString id, int version)
{
    return withoutComponentVersion(std::move(project), std::move(id), version);
}

Object withoutComponentVersion(Object project, QString id, qint64 version)
{
    const QStringList used{graphsUsingComponent(project, id, version)};
    if (!used.isEmpty())
        fail(QString("%1 version %2 is used in %3. Expand or delete its nodes there first.")
                 .arg(id)
                 .arg(version)
                 .arg(used.join(", ")));
    Array retained;
    for (const QJsonValue value : project["components"].toArray())
    {
        const auto component{value.toObject()};
        if (component["id"] != id || component["version"] != QJsonValue{version})
            retained.append(value);
    }
    project["components"] = retained;
    return project;
}

Object withGraph(Object project, const Object& graph)
{
    return detail::withGraphNotices(std::move(project), graph, nullptr);
}

Object detail::withGraphNotices(Object project, const Object& graph, QStringList* notices)
{
    const QString issue{structureIssue(graph)};
    if (!issue.isEmpty())
        fail(issue);
    auto graphs{project["graphs"].toArray()};
    if (graphIds(project).contains(graph["id"].toString()))
        fail("The project already has a graph with the ID " + graph["id"].toString() + ".");
    if (graphs.size() >= projectGraphLimit)
        fail(QString("A project holds at most %1 graphs.").arg(projectGraphLimit));
    graphs.append(graph);
    project["graphs"] = graphs;
    return detail::joinProjectComponents(withActiveGraph(std::move(project), graph["id"].toString()), notices);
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
    if (QStringList({view_keys::positionsKey, view_keys::selectionKey, view_keys::viewportKey}).contains(key) ||
        key.isEmpty())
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
