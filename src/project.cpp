#include "internal.h"
#include <QSet>

namespace smartflow {
using detail::fail;
using detail::identifier;

QStringList graphIds(const Object& project) {
    QStringList ids;
    for (auto v : project["graphs"].toArray())
        ids << v.toObject()["id"].toString();
    return ids;
}
QString activeGraph(const Object& project) {
    auto ids = graphIds(project);
    auto id = project["workspace"].toObject()["active"].toString();
    return ids.contains(id) ? id : ids.value(0);
}
Object withActiveGraph(Object project, QString graphId) {
    if (!graphIds(project).contains(graphId))
        fail("The project has no graph " + graphId + ".");
    auto state = project["workspace"].toObject();
    state["active"] = graphId;
    project["workspace"] = state;
    return project;
}
QString projectIssue(const Object& p) {
    if (p["projectVersion"] != 1 || !identifier(p["id"]))
        return "Expected a version-1 project with a valid ID.";
    auto graphs = p["graphs"].toArray();
    if (graphs.isEmpty() || graphs.size() > 64)
        return "A project needs 1–64 graphs.";
    QSet<QString> seen;
    for (auto v : graphs) {
        auto issue = structureIssue(v.toObject());
        if (!issue.isEmpty())
            return issue;
        auto id = v.toObject()["id"].toString();
        if (seen.contains(id))
            return "Duplicate graph ID " + id + ".";
        seen.insert(id);
    }
    auto state = p["workspace"].toObject();
    bool views = !state.contains("graphs") || state["graphs"].isObject();
    for (auto view : state["graphs"].toObject())
        views &= view.isObject();
    if ((p.contains("components") && !p["components"].isArray()) ||
        (p.contains("workspace") && !p["workspace"].isObject()) || !views)
        return "Invalid project components or workspace.";
    return {};
}
// The version-1 workspace stored for one graph, before readWorkspace fills its defaults.
static Object storedView(const Object& project, const QJsonValue& graph) {
    auto state = project["workspace"].toObject();
    auto view = state["graphs"].toObject()[graph.toObject()["id"].toString()].toObject();
    Object w{{"workspaceVersion", 1}, {"graph", graph}};
    for (auto key : {"positions", "selection", "viewport"})
        if (view.contains(key))
            w[key] = view[key];
    // A graph without stored view state opens like a bare graph, with its first node selected.
    if (!view.contains("selection"))
        w["selection"] = graph.toObject()["nodes"].toArray().first().toObject()["id"];
    for (auto key : {"panels", "column", "row"})
        if (state.contains(key))
            w[key] = state[key];
    return w;
}
Object workspaceOf(const Object& project, QString graphId) {
    if (graphId.isEmpty())
        graphId = activeGraph(project);
    for (auto v : project["graphs"].toArray())
        if (v.toObject()["id"] == graphId)
            return readWorkspace(storedView(project, v), false);
    fail("The project has no graph " + graphId + ".");
    return {};
}
Object withWorkspace(Object project, const Object& workspace) {
    auto graph = workspace["graph"].toObject();
    auto issue = structureIssue(graph);
    if (!issue.isEmpty())
        fail(issue);
    auto ids = graphIds(project);
    auto id = graph["id"].toString(), active = activeGraph(project);
    if (id != active && ids.contains(id))
        fail("The project already has a graph with the ID " + id + ".");
    auto graphs = project["graphs"].toArray();
    if (ids.isEmpty())
        graphs.append(graph);
    else
        graphs[ids.indexOf(active)] = graph;
    project["graphs"] = graphs;
    auto state = project["workspace"].toObject(), views = state["graphs"].toObject();
    // A replacement graph with another ID takes over the slot, including its unknown view keys.
    auto view = views[active].toObject();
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
Object readProject(Object input, bool imported) {
    if (!input.contains("projectVersion")) {
        auto w = readWorkspace(input, imported);
        return withWorkspace({{"projectVersion", 1},
                              {"id", w["graph"].toObject()["id"]},
                              {"graphs", Array{}},
                              {"components", Array{}}},
                             w);
    }
    if (input["projectVersion"] != 1)
        fail("Unsupported project version.");
    auto issue = projectIssue(input);
    if (!issue.isEmpty())
        fail(issue);
    auto state = input["workspace"].toObject(), views = state["graphs"].toObject();
    Object clean;
    for (auto v : input["graphs"].toArray()) {
        auto id = v.toObject()["id"].toString();
        clean = readWorkspace(storedView(input, v), imported);
        auto view = views[id].toObject();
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

Object withComponent(Object project, const Object& component) {
    auto issue = componentIssue(component);
    if (!issue.isEmpty())
        fail(issue);
    auto list = project["components"].toArray();
    for (auto v : list) {
        auto e = v.toObject();
        if (e["id"] != component["id"] || e["version"] != component["version"])
            continue;
        if (e == component)
            return project;
        fail(QString("The project already has a different component %1 version %2.")
                 .arg(e["id"].toString())
                 .arg(e["version"].toInt()));
    }
    list.append(component);
    project["components"] = list;
    return project;
}
Object withoutComponent(Object project, QString id, int version) {
    Array list;
    for (auto v : project["components"].toArray())
        if (v.toObject()["id"] != id || v.toObject()["version"] != version)
            list.append(v);
    project["components"] = list;
    return project;
}
Object withGraph(Object project, const Object& graph) {
    auto issue = structureIssue(graph);
    if (!issue.isEmpty())
        fail(issue);
    auto graphs = project["graphs"].toArray();
    if (graphIds(project).contains(graph["id"].toString()))
        fail("The project already has a graph with the ID " + graph["id"].toString() + ".");
    if (graphs.size() >= 64)
        fail("A project holds at most 64 graphs.");
    graphs.append(graph);
    project["graphs"] = graphs;
    return withActiveGraph(project, graph["id"].toString());
}
Object withoutGraph(Object project, QString graphId) {
    auto ids = graphIds(project);
    if (!ids.contains(graphId))
        fail("The project has no graph " + graphId + ".");
    if (ids.size() == 1)
        fail("A project keeps at least one graph.");
    auto active = activeGraph(project);
    auto graphs = project["graphs"].toArray();
    graphs.removeAt(ids.indexOf(graphId));
    ids.removeAll(graphId);
    project["graphs"] = graphs;
    auto state = project["workspace"].toObject(), views = state["graphs"].toObject();
    views.remove(graphId);
    state["graphs"] = views;
    state["active"] = active == graphId ? ids.first() : active;
    project["workspace"] = state;
    return project;
}
QJsonValue viewValue(const Object& project, QString key, QString graphId) {
    if (graphId.isEmpty())
        graphId = activeGraph(project);
    return project["workspace"].toObject()["graphs"].toObject()[graphId].toObject().value(key);
}
Object withViewValue(Object project, QString key, QJsonValue value, QString graphId) {
    if (graphId.isEmpty())
        graphId = activeGraph(project);
    if (!graphIds(project).contains(graphId))
        fail("The project has no graph " + graphId + ".");
    if (QStringList({"positions", "selection", "viewport"}).contains(key) || key.isEmpty())
        fail(key + " belongs to the graph's workspace view.");
    auto state = project["workspace"].toObject(), views = state["graphs"].toObject();
    auto view = views[graphId].toObject();
    if (value.isUndefined())
        view.remove(key);
    else
        view[key] = value;
    views[graphId] = view;
    state["graphs"] = views;
    project["workspace"] = state;
    return project;
}
} // namespace smartflow
