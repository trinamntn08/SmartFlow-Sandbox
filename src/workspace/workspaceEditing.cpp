#include "workspaceEditing.h"
#include "workspaceState.h"
#include <smartflow/workspaceData.h>
#include <smartflow/graphData.h>
#include <smartflow/validation.h>
#include <smartflow/project.h>

namespace smartflow
{
static Object historyEntry(Object workspace)
{
    return {{"graph", workspace["graph"]}, {"positions", workspace["positions"]}};
}

static Object restoreEntry(Object workspace, Object entry)
{
    workspace["graph"] = entry["graph"];
    workspace["positions"] = entry["positions"];
    auto graph{entry["graph"].toObject()};
    if (findNode(graph, workspace["selection"].toString()).isEmpty())
        workspace["selection"] = graph["nodes"].toArray().first().toObject()["id"];
    return workspace;
}

WorkspaceEditing::WorkspaceEditing(WorkspaceState& workspaceState) : workspaceState(workspaceState) {}

void WorkspaceEditing::travel(bool back)
{
    WorkspaceState::ProjectState::History& history{workspaceState.projectState.activeHistory};
    QList<Object>& from{back ? history.undoEntries : history.redoEntries};
    QList<Object>& to{back ? history.redoEntries : history.undoEntries};
    if (from.isEmpty())
        return;
    Object entry{from.takeLast()};
    to.append(historyEntry(workspaceState.projectState.activeWorkspace));
    if (!apply(restoreEntry(workspaceState.projectState.activeWorkspace, entry)))
    {
        to.removeLast();
        from.append(entry);
    }
}

bool WorkspaceEditing::load(Object workflowData)
{
    try
    {
        // A graph or workspace replaces only the active graph; a project replaces all graphs.
        if (!workflowData.contains("projectVersion"))
        {
            Object next{readWorkspace(workflowData)};
            withWorkspace(workspaceState.projectState.project,
                          next); // throws before anything changes when another graph has this ID
            workspaceState.view->discardUseDrafts();
            workspaceState.execution.invalidate();
            workspaceState.view->discardInspectorDrafts();
            if (next != workspaceState.projectState.activeWorkspace)
                return apply(next, true);
            workspaceState.view->refresh();
            return true;
        }
        workflowData.remove("autosaveRevision");
        Object next{readProject(workflowData)};
        Object view{workspaceOf(next)};
        workspaceState.execution.invalidate();
        workspaceState.projectState.activeHistory = {};
        workspaceState.projectState.inactiveHistories.clear();
        present(next, view);
        return true;
    }
    catch (const std::exception& e)
    {
        workspaceState.showIssue(QString::fromUtf8(e.what()));
        return false;
    }
}

bool WorkspaceEditing::activate(QString id)
{
    Object next;
    Object view;
    try
    {
        next = withActiveGraph(workspaceState.projectState.project, id);
        view = workspaceOf(next);
    }
    catch (const std::exception& e)
    {
        workspaceState.showIssue(QString::fromUtf8(e.what()));
        return false;
    }
    QString current{activeGraph(workspaceState.projectState.project)};
    if (id == current)
        return true;
    // Each graph keeps its own undo history when the active graph changes.
    workspaceState.execution.invalidate();
    workspaceState.projectState.inactiveHistories[current] = workspaceState.projectState.activeHistory;
    workspaceState.projectState.activeHistory = workspaceState.projectState.inactiveHistories.take(id);
    present(next, view);
    return true;
}

// Shows a loaded project or another active graph. This is not an undo step.
void WorkspaceEditing::present(Object nextProject, Object view)
{
    // A replacement workspace can use the same graph/tool IDs. Drafts in its predecessor's controls
    // must not survive the transition or commit when those controls lose focus.
    workspaceState.view->discardUseDrafts();
    Object old{workspaceState.projectState.activeWorkspace};
    bool changed{workspaceState.projectState.project != nextProject};
    workspaceState.projectState.project = nextProject;
    workspaceState.projectState.activeWorkspace = view;
    workspaceState.view->discardInspectorDrafts();
    workspaceState.view->refresh();
    if (changed)
    {
        workspaceState.files.store();
        emit workspaceState.ui->projectChanged(workspaceState.projectState.project);
    }
    if (old != workspaceState.projectState.activeWorkspace)
        emit workspaceState.ui->workspaceChanged(workspaceState.projectState.activeWorkspace);
    if (old["selection"] != workspaceState.projectState.activeWorkspace["selection"] ||
        old["graph"].toObject()["id"] != workspaceState.projectState.activeWorkspace["graph"].toObject()["id"])
        emit workspaceState.ui->selectionChanged(workspaceState.projectState.activeWorkspace["selection"].toString());
    announceUse();
}

bool WorkspaceEditing::apply(Object next, bool history, Object base)
{
    if (next == workspaceState.projectState.activeWorkspace && base.isEmpty())
        return true;
    // Compose and validate the replacement before changing retained editor state.
    Object composed;
    try
    {
        composed = withWorkspace(base.isEmpty() ? workspaceState.projectState.project : base, next);
    }
    catch (const std::exception& e)
    {
        return workspaceState.refuse(QString::fromUtf8(e.what()));
    }
    if (history)
    {
        workspaceState.projectState.activeHistory.undoEntries.append(
            historyEntry(workspaceState.projectState.activeWorkspace));
        if (workspaceState.projectState.activeHistory.undoEntries.size() > 100)
            workspaceState.projectState.activeHistory.undoEntries.removeFirst();
        workspaceState.projectState.activeHistory.redoEntries.clear();
    }
    if (workspaceState.projectState.activeWorkspace["graph"] != next["graph"])
        workspaceState.execution.invalidate();
    // Publish the accepted workspace to views, recovery, and host listeners together.
    Object old{workspaceState.projectState.activeWorkspace};
    workspaceState.projectState.activeWorkspace = next;
    workspaceState.projectState.project = composed;
    workspaceState.view->refresh();
    workspaceState.files.store();
    emit workspaceState.ui->workspaceChanged(workspaceState.projectState.activeWorkspace);
    emit workspaceState.ui->projectChanged(workspaceState.projectState.project);
    if (old["selection"] != workspaceState.projectState.activeWorkspace["selection"])
        emit workspaceState.ui->selectionChanged(workspaceState.projectState.activeWorkspace["selection"].toString());
    announceUse();
    return true;
}

void WorkspaceEditing::select(QString id)
{
    Object next{workspaceState.projectState.activeWorkspace};
    next["selection"] = id;
    apply(next);
}

void WorkspaceEditing::setView(Object view)
{
    Object next{workspaceState.projectState.activeWorkspace};
    next["viewport"] = view;
    apply(next);
}

bool WorkspaceEditing::editGraph(Object graph, Object positions, QString selection)
{
    Object nextWorkspace{workspaceState.projectState.activeWorkspace};
    nextWorkspace["graph"] = graph;
    nextWorkspace["positions"] = positions;
    nextWorkspace["selection"] = selection;
    return apply(nextWorkspace, true);
}

void WorkspaceEditing::updateNode(Object node)
{
    Object graph{workspaceState.ui->graph()};
    auto nodes{graph["nodes"].toArray()};
    for (int i{0}; i < nodes.size(); ++i)
        if (nodes[i].toObject()["id"] == node["id"])
            nodes[i] = node;
    graph["nodes"] = nodes;
    editGraph(graph, workspaceState.projectState.activeWorkspace["positions"].toObject(), node["id"].toString());
}

// A new node of a registered step with its first algorithm and an ID the graph does not use yet.
Object WorkspaceEditing::stepNode(const Object& contract, const Object& graph) const
{
    const Step* step{workspaceState.registry.step(contract)};
    if (!step || step->algorithms.isEmpty())
        return {};
    const Object algorithm{step->algorithms.first().descriptor};
    QString base{contract.value("id").toString().replace('.', '-')};
    QString id{base};
    for (int i{2}; !findNode(graph, id).isEmpty(); ++i)
        id = base + "-" + QString::number(i);
    const Object contractReference{{"id", contract["id"].toString()}, {"version", contract["version"].toInteger()}};
    const Object algorithmReference{{"id", algorithm["id"].toString()}, {"version", algorithm["version"].toInteger()}};
    return {{"id", id},
            {"contract", contractReference},
            {"algorithm", algorithmReference},
            {"params", defaults(algorithm)}};
}

void WorkspaceEditing::add(Object contract, QPointF position)
{
    Object graph{workspaceState.ui->graph()};
    auto nodes{graph["nodes"].toArray()};
    if (nodes.size() >= 64)
    {
        workspaceState.showIssue("The graph already has 64 steps.");
        return;
    }
    const Object node{stepNode(contract, graph)};
    if (node.isEmpty())
        return;
    auto id{node.value("id").toString()};
    nodes.append(node);
    graph["nodes"] = nodes;
    auto positions{workspaceState.projectState.activeWorkspace["positions"].toObject()};
    positions[id] = Object{{"x", position.x()}, {"y", position.y()}};
    editGraph(graph, positions, id);
}

void WorkspaceEditing::erase(QString id)
{
    Object graph{workspaceState.ui->graph()};
    auto existingNodes{graph["nodes"].toArray()};
    if (existingNodes.size() <= 1 || findNode(graph, id).isEmpty())
        return;
    Array nodes;
    Array edges;
    for (const QJsonValue& value : existingNodes)
        if (value.toObject()["id"] != id)
            nodes.append(value);
    for (const QJsonValue& value : graph["edges"].toArray())
    {
        auto edge{value.toObject()};
        if (edge["from"].toObject()["node"] != id && edge["to"].toObject()["node"] != id)
            edges.append(edge);
    }
    graph["nodes"] = nodes;
    graph["edges"] = edges;
    auto positions{workspaceState.projectState.activeWorkspace["positions"].toObject()};
    positions.remove(id);
    auto selected{workspaceState.projectState.activeWorkspace["selection"].toString()};
    editGraph(graph, positions, selected == id ? nodes.first().toObject()["id"].toString() : selected);
}

void WorkspaceEditing::connectPorts(Object from, Object to, Object previous)
{
    Object graph{workspaceState.ui->graph()};
    Array edges;
    for (const QJsonValue& edgeValue : graph["edges"].toArray())
    {
        auto destination{edgeValue.toObject()["to"].toObject()};
        if (destination != to && destination != previous)
            edges.append(edgeValue);
    }
    graph["edges"] = edges;
    if (!from.isEmpty())
    {
        QString issue{wireIssue(graph, workspaceState.registry, from, to)};
        if (!issue.isEmpty())
        {
            workspaceState.showIssue(issue);
            return;
        }
        if (edges.size() >= 256)
        {
            workspaceState.showIssue("Connection limit reached.");
            return;
        }
        edges.append(Object{{"from", from}, {"to", to}});
        graph["edges"] = edges;
    }
    editGraph(graph, workspaceState.projectState.activeWorkspace["positions"].toObject(), to["node"].toString());
}

void WorkspaceEditing::setProject(Object next)
{
    if (next == workspaceState.projectState.project)
        return;
    workspaceState.projectState.project = next;
    workspaceState.view->refresh();
    workspaceState.files.store();
    emit workspaceState.ui->projectChanged(workspaceState.projectState.project);
    announceUse();
}

void WorkspaceEditing::setUse(QString key, QJsonValue value)
{
    // Read through a constant object: what else the view keeps under "use" stays as it is.
    const auto saved{viewValue(workspaceState.projectState.project, "use").toObject()};
    if (saved.value(key) == value)
        return;
    Object next{saved};
    next[key] = value;
    try
    {
        setProject(withViewValue(workspaceState.projectState.project, "use", next));
    }
    catch (const std::exception& e)
    {
        workspaceState.refuse(QString::fromUtf8(e.what()));
    }
}

void WorkspaceEditing::announceUse()
{
    bool on{workspaceState.ui->useMode()};
    if (on == workspaceState.projectState.announcedUse)
        return;
    workspaceState.projectState.announcedUse = on;
    emit workspaceState.ui->useModeChanged(on);
}

bool WorkspaceEditing::addGraph(Object graph)
{
    Object next;
    Object view;
    try
    {
        next = withGraph(workspaceState.projectState.project, graph);
        view = workspaceOf(next);
        next = withWorkspace(next, view); // the new graph starts with a stored view, like a loaded one
    }
    catch (const std::exception& e)
    {
        return workspaceState.refuse(QString::fromUtf8(e.what()));
    }
    workspaceState.execution.invalidate();
    workspaceState.projectState.inactiveHistories[activeGraph(workspaceState.projectState.project)] =
        workspaceState.projectState.activeHistory;
    workspaceState.projectState.activeHistory = {};
    present(next, view);
    return true;
}

bool WorkspaceEditing::removeGraph(QString id)
{
    Object next;
    Object view;
    try
    {
        next = withoutGraph(workspaceState.projectState.project, id);
        view = workspaceOf(next);
    }
    catch (const std::exception& e)
    {
        return workspaceState.refuse(QString::fromUtf8(e.what()));
    }
    workspaceState.execution.invalidate();
    if (id == activeGraph(workspaceState.projectState.project))
        workspaceState.projectState.activeHistory =
            workspaceState.projectState.inactiveHistories.take(activeGraph(next));
    else
        workspaceState.projectState.inactiveHistories.remove(id);
    present(next, view);
    return true;
}
} // namespace smartflow
