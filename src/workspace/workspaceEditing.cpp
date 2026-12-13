#include "workspaceEditing.h"
#include "workspaceState.h"
#include <smartflow/workspaceData.h>
#include <smartflow/graphData.h>
#include <smartflow/validation.h>
#include <smartflow/project.h>
#include <QPointer>
#include <utility>

namespace smartflow
{
WorkspaceEditing::WorkspaceEditing(WorkspaceState& workspaceState) : workspaceState(workspaceState) {}

void WorkspaceEditing::travel(bool back)
{
    const WorkspaceHistory::Direction direction{back ? WorkspaceHistory::Direction::Undo
                                                     : WorkspaceHistory::Direction::Redo};
    const Object& current{workspaceState.projectState.workspace()};
    Object destination{workspaceState.history.destination(current, direction)};
    if (destination.isEmpty())
        return;
    WorkspaceDocument next;
    try
    {
        next = prepareWorkspace(std::move(destination));
    }
    catch (const std::exception& e)
    {
        workspaceState.refuse(QString::fromUtf8(e.what()));
        return;
    }
    workspaceState.history.advance(current, direction);
    acceptWorkspace(std::move(next), false);
}

bool WorkspaceEditing::load(Object workflowData)
{
    // A graph or workspace replaces only the active graph; a project replaces all graphs.
    WorkspaceDocument next;
    const bool project{workflowData.contains("projectVersion")};
    try
    {
        if (project)
        {
            workflowData.remove("autosaveRevision");
            next.project = readProject(workflowData);
            next.workspace = workspaceOf(next.project);
        }
        else
            next = prepareWorkspace(readWorkspace(workflowData));
    }
    catch (const std::exception& e)
    {
        workspaceState.showIssue(QString::fromUtf8(e.what()));
        return false;
    }
    if (project)
    {
        workspaceState.history.clear();
        present(std::move(next));
    }
    else
        acceptWorkspace(std::move(next), true, true);
    return true;
}

void WorkspaceEditing::importWorkflow(Object graph, const QString& name)
{
    Object view{workspaceFor(std::move(graph))};
    const Object& previous{workspaceState.projectState.workspace()};
    for (const char* key : {"panels", "row", "column"})
        view[key] = previous[key];
    WorkspaceDocument next{prepareWorkspace(std::move(view))};

    QString libraryIssue;
    try
    {
        workspaceState.workflowLibrary.remember(name, next.workspace.value("graph").toObject());
    }
    catch (const std::exception& e)
    {
        libraryIssue = QString("Workflow opened. Could not update its library entry: ") + QString::fromUtf8(e.what());
    }
    const QPointer<WorkflowWorkspaceWidget> editor{workspaceState.ui};
    acceptWorkspace(std::move(next), true, true);
    if (editor && !libraryIssue.isEmpty())
        workspaceState.showIssue(libraryIssue);
}

bool WorkspaceEditing::activate(QString id)
{
    WorkspaceDocument next;
    try
    {
        next.project = withActiveGraph(workspaceState.projectState.project(), id);
        next.workspace = workspaceOf(next.project);
    }
    catch (const std::exception& e)
    {
        workspaceState.showIssue(QString::fromUtf8(e.what()));
        return false;
    }
    QString current{activeGraph(workspaceState.projectState.project())};
    if (id == current)
        return true;
    // Each graph keeps its own undo history when the active graph changes.
    workspaceState.history.switchGraph(current, id);
    present(std::move(next));
    return true;
}

void WorkspaceEditing::restore(Object project)
{
    Object restored{readProject(std::move(project), false)};
    Object view{workspaceOf(restored)};
    publish({std::move(restored), std::move(view)}, Publication::Startup);
}

// Shows a loaded project or another active graph. This is not an undo step.
void WorkspaceEditing::present(WorkspaceDocument next, bool replacingGraph)
{
    workspaceState.execution.invalidate(replacingGraph);
    // A replacement workspace can use the same graph/tool IDs. Drafts in its predecessor's controls
    // must not survive the transition or commit when those controls lose focus.
    workspaceState.view->discardDrafts();
    publish(std::move(next), Publication::Replacement);
}

static bool graphIdChanged(const Object& previous, const Object& next)
{
    return previous.value("graph").toObject().value("id") != next.value("graph").toObject().value("id");
}

static WorkspaceView::Changes changedViews(const WorkspaceDocument& previous, const WorkspaceDocument& next)
{
    const Object& oldView{previous.workspace};
    const Object& newView{next.workspace};
    if (oldView.value("graph") != newView.value("graph"))
        return WorkspaceView::Document;

    WorkspaceView::Changes changes;
    if (oldView.value("selection") != newView.value("selection"))
        changes |= WorkspaceView::Selection;
    if (oldView.value("positions") != newView.value("positions") ||
        oldView.value("viewport") != newView.value("viewport"))
        changes |= WorkspaceView::Canvas;
    if (oldView.value("panels") != newView.value("panels") || oldView.value("row") != newView.value("row") ||
        oldView.value("column") != newView.value("column"))
        changes |= WorkspaceView::Panels;
    if (previous.project.value("components") != next.project.value("components"))
        changes |= WorkspaceView::ComponentLibrary;
    if (oldView == newView && viewValue(previous.project, "use") != viewValue(next.project, "use"))
        changes |= WorkspaceView::UseView;
    return changes;
}

void WorkspaceEditing::publish(WorkspaceDocument next, Publication publication)
{
    WorkspaceDocument& document{workspaceState.projectState.document};
    const bool projectChanged{document.project != next.project};
    const bool workspaceChanged{document.workspace != next.workspace};
    const bool replacement{publication == Publication::Replacement};
    const WorkspaceView::Changes changes{replacement || publication == Publication::Reload
                                             ? WorkspaceView::Changes{WorkspaceView::Document}
                                             : changedViews(document, next)};
    if (!projectChanged && !workspaceChanged)
    {
        if (publication != Publication::Startup)
            workspaceState.view->refresh(changes);
        return;
    }
    const bool selectionChanged{document.workspace.value("selection") != next.workspace.value("selection") ||
                                (replacement && graphIdChanged(document.workspace, next.workspace))};
    document = std::move(next);
    if (publication == Publication::Startup)
        return;
    // A direct callback can publish a newer edit. It takes over the save and only the
    // notifications it changes, e.g. switching Use mode leaves a pending selection intact.
    const quint64 revision{++documentRevision};
    if (projectChanged)
        projectRevision = revision;
    if (workspaceChanged)
        workspaceRevision = revision;
    if (selectionChanged)
        selectionRevision = revision;
    // Both refresh and store can report a diagnostic. Any direct receiver can close the editor.
    const QPointer<WorkflowWorkspaceWidget> editor{workspaceState.ui};
    workspaceState.view->refresh(changes);
    if (editor && revision == documentRevision)
        workspaceState.files.store();
    if (editor && replacement && revision == projectRevision)
        emit editor->projectChanged(document.project);
    if (editor && revision == workspaceRevision)
        emit editor->workspaceChanged(document.workspace);
    if (editor && !replacement && revision == projectRevision)
        emit editor->projectChanged(document.project);
    if (editor && revision == selectionRevision)
        emit editor->selectionChanged(document.workspace.value("selection").toString());
    if (editor && revision == documentRevision)
        announceUse();
}

bool WorkspaceEditing::apply(Object next, bool history, Object base)
{
    if (next == workspaceState.projectState.workspace() && base.isEmpty())
        return true;
    // Compose and validate the replacement before changing retained editor state.
    WorkspaceDocument prepared;
    try
    {
        prepared = prepareWorkspace(std::move(next), base);
    }
    catch (const std::exception& e)
    {
        return workspaceState.refuse(QString::fromUtf8(e.what()));
    }
    acceptWorkspace(std::move(prepared), history);
    return true;
}

WorkspaceDocument WorkspaceEditing::prepareWorkspace(Object next, const Object& base) const
{
    const Object& project{workspaceState.projectState.project()};
    if (base.isEmpty() && next == workspaceState.projectState.workspace())
        return {project, std::move(next)};
    return {withWorkspace(base.isEmpty() ? project : base, next), std::move(next)};
}

void WorkspaceEditing::acceptWorkspace(WorkspaceDocument next, bool history, bool loading)
{
    const Object& previous{workspaceState.projectState.workspace()};
    if (history && previous != next.workspace)
        workspaceState.history.record(previous);
    if (loading)
        workspaceState.view->discardDrafts();
    if (loading || previous.value("graph") != next.workspace.value("graph"))
        workspaceState.execution.invalidate(loading || graphIdChanged(previous, next.workspace));
    publish(std::move(next), loading ? Publication::Reload : Publication::Edit);
}

void WorkspaceEditing::select(QString id)
{
    Object next{workspaceState.projectState.workspace()};
    next["selection"] = id;
    apply(next);
}

void WorkspaceEditing::setView(Object view)
{
    Object next{workspaceState.projectState.workspace()};
    next["viewport"] = view;
    apply(next);
}

bool WorkspaceEditing::editGraph(Object graph, Object positions, QString selection)
{
    Object nextWorkspace{workspaceState.projectState.workspace()};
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
    editGraph(graph, workspaceState.projectState.workspace()["positions"].toObject(), node["id"].toString());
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
    auto positions{workspaceState.projectState.workspace()["positions"].toObject()};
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
    auto positions{workspaceState.projectState.workspace()["positions"].toObject()};
    positions.remove(id);
    auto selected{workspaceState.projectState.workspace()["selection"].toString()};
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
    editGraph(graph, workspaceState.projectState.workspace()["positions"].toObject(), to["node"].toString());
}

void WorkspaceEditing::setProject(Object next)
{
    if (next != workspaceState.projectState.project())
        publish({std::move(next), workspaceState.projectState.workspace()});
}

void WorkspaceEditing::setUse(QString key, QJsonValue value)
{
    // Read through a constant object: what else the view keeps under "use" stays as it is.
    const auto saved{viewValue(workspaceState.projectState.project(), "use").toObject()};
    if (saved.value(key) == value)
        return;
    Object next{saved};
    next[key] = value;
    try
    {
        setProject(withViewValue(workspaceState.projectState.project(), "use", next));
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
    WorkspaceDocument next;
    try
    {
        next.project = withGraph(workspaceState.projectState.project(), graph);
        next.workspace = workspaceOf(next.project);
        next.project = withWorkspace(next.project, next.workspace); // the new graph starts with a stored view
    }
    catch (const std::exception& e)
    {
        return workspaceState.refuse(QString::fromUtf8(e.what()));
    }
    workspaceState.history.switchGraph(activeGraph(workspaceState.projectState.project()), activeGraph(next.project));
    present(std::move(next));
    return true;
}

bool WorkspaceEditing::removeGraph(QString id)
{
    WorkspaceDocument next;
    try
    {
        next.project = withoutGraph(workspaceState.projectState.project(), id);
        next.workspace = workspaceOf(next.project);
    }
    catch (const std::exception& e)
    {
        return workspaceState.refuse(QString::fromUtf8(e.what()));
    }
    const QString current{activeGraph(workspaceState.projectState.project())};
    workspaceState.history.removeGraph(id, current, activeGraph(next.project));
    present(std::move(next), id == current);
    return true;
}
} // namespace smartflow
