#include "workspaceEditing.h"
#include "../flow/graphTypes.h"
#include "workspaceHelpers.h"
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
    const Object current{workspaceState.projectState.workspace()};
    Object destination{workspaceState.history.destination(current, direction)};
    if (destination.isEmpty())
        return;
    Object nextProject;
    try
    {
        nextProject = prepareWorkspace(destination);
    }
    catch (const std::exception& e)
    {
        workspaceState.refuse(QString::fromUtf8(e.what()));
        return;
    }
    workspaceState.history.advance(current, WorkspaceState::ProjectState::workspaceForProject(nextProject), direction);
    acceptWorkspace(std::move(nextProject), false);
}

bool WorkspaceEditing::load(Object workflowData)
{
    // A graph or workspace replaces only the active graph; a project replaces all graphs.
    Object nextProject;
    const bool project{workflowData.contains("projectVersion")};
    try
    {
        if (project)
        {
            workflowData.remove("autosaveRevision");
            nextProject = readProject(std::move(workflowData));
        }
        else
            nextProject = prepareWorkspace(readWorkspace(std::move(workflowData)));
    }
    catch (const std::exception& e)
    {
        workspaceState.showIssue(QString::fromUtf8(e.what()));
        return false;
    }
    if (project)
    {
        workspaceState.history.clear();
        present(std::move(nextProject));
    }
    else
        acceptWorkspace(std::move(nextProject), true, true);
    return true;
}

Object WorkspaceEditing::prepareWorkflow(Object graph) const
{
    Object view{workspaceFor(std::move(graph))};
    const Object previous{workspaceState.projectState.workspace()};
    for (const char* key : {"panels", "row", "column"})
        view[key] = previous[key];
    return prepareWorkspace(view);
}

void WorkspaceEditing::loadWorkflow(Object graph)
{
    if (graph == workspaceState.activeGraph())
        return;
    Object nextProject;
    try
    {
        nextProject = prepareWorkflow(std::move(graph));
    }
    catch (const std::exception& e)
    {
        workspaceState.showIssue(QString::fromUtf8(e.what()));
        return;
    }
    acceptWorkspace(std::move(nextProject), true, true);
}

void WorkspaceEditing::importWorkflow(Object graph, const QString& name)
{
    Object nextProject{prepareWorkflow(std::move(graph))};

    QString libraryIssue;
    try
    {
        workspaceState.workflowLibrary.remember(name, WorkspaceState::ProjectState::activeGraphForProject(nextProject));
    }
    catch (const std::exception& e)
    {
        libraryIssue = QString("Workflow opened. Could not update its library entry: ") + QString::fromUtf8(e.what());
    }
    const QPointer<WorkspaceState> alive{&workspaceState};
    acceptWorkspace(std::move(nextProject), true, true);
    if (alive && !libraryIssue.isEmpty())
        workspaceState.showIssue(libraryIssue);
}

bool WorkspaceEditing::activate(QString id)
{
    const Object& currentProject{workspaceState.projectState.project()};
    const QString current{activeGraph(currentProject)};
    if (id == current)
        return true;
    Object nextProject;
    try
    {
        nextProject = withActiveGraph(currentProject, id);
        nextProject = withWorkspace(nextProject, workspaceOf(nextProject));
    }
    catch (const std::exception& e)
    {
        workspaceState.showIssue(QString::fromUtf8(e.what()));
        return false;
    }
    // Each graph keeps its own undo history when the active graph changes.
    workspaceState.history.switchGraph(current, id);
    present(std::move(nextProject));
    return true;
}

void WorkspaceEditing::restore(Object project)
{
    publish(readProject(std::move(project), false), Publication::Startup);
}

// Shows a loaded project or another active graph. This is not an undo step.
void WorkspaceEditing::present(Object nextProject)
{
    workspaceState.execution.invalidate(true);
    // A replacement workspace can use the same graph/tool IDs. Drafts in its predecessor's controls
    // must not survive the transition or commit when those controls lose focus.
    emit workspaceState.workspaceAboutToBeReplaced();
    publish(std::move(nextProject), Publication::Replacement);
}

static bool graphIdChanged(const Object& previous, const Object& next)
{
    return previous.value("graph").toObject().value("id") != next.value("graph").toObject().value("id");
}

static WorkspaceChanges changedViews(const Object& previous, const Object& next, const Object& oldView,
                                     const Object& newView)
{
    if (oldView.value("graph") != newView.value("graph"))
        return WorkspaceChange::Document;

    WorkspaceChanges changes;
    if (oldView.value("selection") != newView.value("selection"))
        changes |= WorkspaceChange::Selection;
    if (oldView.value("positions") != newView.value("positions") ||
        oldView.value("viewport") != newView.value("viewport"))
        changes |= WorkspaceChange::Canvas;
    if (oldView.value("panels") != newView.value("panels") || oldView.value("row") != newView.value("row") ||
        oldView.value("column") != newView.value("column"))
        changes |= WorkspaceChange::Panels;
    if (previous.value("components") != next.value("components"))
        changes |= WorkspaceChange::ComponentLibrary;
    if (graphIds(previous) != graphIds(next))
        changes |= WorkspaceChange::GraphList;
    if (oldView == newView && viewValue(previous, "use") != viewValue(next, "use"))
        changes |= WorkspaceChange::UseView;
    return changes;
}

void WorkspaceEditing::publish(Object nextProject, Publication publication)
{
    Object& currentProject{workspaceState.projectState.projectData};
    const Object previousWorkspace{workspaceState.projectState.workspace()};
    const Object nextWorkspace{WorkspaceState::ProjectState::workspaceForProject(nextProject)};
    const bool projectChanged{currentProject != nextProject};
    const bool workspaceChanged{previousWorkspace != nextWorkspace};
    const bool replacement{publication == Publication::Replacement};
    const WorkspaceChanges changes{replacement || publication == Publication::Reload
                                       ? WorkspaceChanges{WorkspaceChange::Document}
                                       : changedViews(currentProject, nextProject, previousWorkspace, nextWorkspace)};
    // Both refresh and store can report a diagnostic. Any direct receiver can close the workspace widget.
    const QPointer<WorkspaceState> alive{&workspaceState};
    if (!projectChanged)
    {
        if (publication != Publication::Startup)
        {
            emit workspaceState.workspaceUpdated(changes);
            if (alive)
                alive->execution.announceRunInvalidation();
        }
        return;
    }
    const bool selectionChanged{previousWorkspace.value("selection") != nextWorkspace.value("selection") ||
                                (replacement && graphIdChanged(previousWorkspace, nextWorkspace))};
    currentProject = std::move(nextProject);
    if (publication == Publication::Startup)
        return;
    // A direct callback can publish a newer edit. It takes over the save and only the
    // notifications it changes, e.g. switching Use mode leaves a pending selection intact.
    const quint64 revision{++documentRevision};
    if (workspaceChanged)
        workspaceRevision = revision;
    if (selectionChanged)
        selectionRevision = revision;
    emit workspaceState.workspaceUpdated(changes);
    if (alive && revision == documentRevision)
        workspaceState.files.store();
    if (alive)
        alive->execution.announceRunInvalidation();
    if (alive && replacement && revision == documentRevision)
        emit alive->projectChanged(alive->projectState.project());
    if (alive && revision == workspaceRevision)
        emit alive->workspaceChanged(nextWorkspace);
    if (alive && !replacement && revision == documentRevision)
        emit alive->projectChanged(alive->projectState.project());
    if (alive && revision == selectionRevision)
        emit alive->selectionChanged(nextWorkspace.value("selection").toString());
    if (alive && revision == documentRevision)
        announceUse();
}

bool WorkspaceEditing::apply(Object next, bool history, Object base, QString* refusal)
{
    if (next == workspaceState.projectState.workspace() && base.isEmpty())
        return true;
    // Compose and validate the replacement before changing retained workspace widget state.
    Object nextProject;
    try
    {
        nextProject = prepareWorkspace(next, base);
    }
    catch (const std::exception& e)
    {
        return workspaceState.refuse(QString::fromUtf8(e.what()), refusal);
    }
    acceptWorkspace(std::move(nextProject), history);
    return true;
}

Object WorkspaceEditing::prepareWorkspace(const Object& workspace, const Object& base) const
{
    return withWorkspace(base.isEmpty() ? workspaceState.projectState.project() : base, workspace);
}

void WorkspaceEditing::acceptWorkspace(Object nextProject, bool history, bool loading)
{
    const Object previous{workspaceState.projectState.workspace()};
    const Object nextWorkspace{WorkspaceState::ProjectState::workspaceForProject(nextProject)};
    if (history)
    {
        const WorkspaceHistory::Scope scope{loading ? WorkspaceHistory::Scope::WorkspaceLoad
                                                    : WorkspaceHistory::Scope::GraphEdit};
        workspaceState.history.record(previous, nextWorkspace, scope);
    }
    if (loading)
        emit workspaceState.workspaceAboutToBeReplaced();
    if (loading || previous.value("graph") != nextWorkspace.value("graph"))
        workspaceState.execution.invalidate(loading || graphIdChanged(previous, nextWorkspace));
    publish(std::move(nextProject), loading ? Publication::Reload : Publication::Edit);
}

void WorkspaceEditing::select(QString id)
{
    Object next{workspaceState.projectState.workspace()};
    next["selection"] = id;
    apply(next);
}

void WorkspaceEditing::setView(QPointF offset, double scale)
{
    Object next{workspaceState.projectState.workspace()};
    auto viewport{next["viewport"].toObject()};
    viewport["x"] = offset.x();
    viewport["y"] = offset.y();
    viewport["scale"] = scale;
    next["viewport"] = viewport;
    apply(std::move(next));
}

void WorkspaceEditing::moveNode(QString id, QPointF point)
{
    const QString ambiguity{ambiguousNodeIssue(workspaceState.activeGraph(), {id})};
    if (!ambiguity.isEmpty())
    {
        workspaceState.refuse(ambiguity);
        return;
    }
    Object next{workspaceState.projectState.workspace()};
    auto positions{next["positions"].toObject()};
    if (!positions.contains(id))
        return;
    auto position{positions[id].toObject()};
    position["x"] = point.x();
    position["y"] = point.y();
    positions[id] = position;
    next["positions"] = positions;
    apply(std::move(next), true);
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
    Object graph{workspaceState.activeGraph()};
    const QString id{node.value("id").toString()};
    const QString issue{ambiguousNodeIssue(graph, {id})};
    if (!issue.isEmpty())
    {
        workspaceState.refuse(issue);
        return;
    }
    auto nodes{graph["nodes"].toArray()};
    for (int i{0}; i < nodes.size(); ++i)
        if (nodes[i].toObject()["id"] == node["id"])
            nodes[i] = node;
    graph["nodes"] = nodes;
    editGraph(graph, workspaceState.projectState.workspace()["positions"].toObject(), id);
}

// A new node of a registered step with its first algorithm and an ID the graph does not use yet.
Object WorkspaceEditing::stepNode(const Object& stepType, const Object& graph) const
{
    const Step* step{workspaceState.registry.step(stepType)};
    if (!step || step->algorithms.isEmpty())
        return {};
    const Object algorithm{step->algorithms.first().descriptor};
    QString base{stepType.value("id").toString().replace('.', '-')};
    QString id{base};
    for (int i{2}; !findNode(graph, id).isEmpty(); ++i)
        id = base + "-" + QString::number(i);
    const Object stepTypeReference{{"id", stepType["id"].toString()}, {"version", stepType["version"].toInteger()}};
    const Object algorithmReference{{"id", algorithm["id"].toString()}, {"version", algorithm["version"].toInteger()}};
    return {{"id", id},
            {"stepType", stepTypeReference},
            {"algorithm", algorithmReference},
            {"params", defaults(algorithm)}};
}

void WorkspaceEditing::add(Object stepType, QPointF position)
{
    Object graph{workspaceState.activeGraph()};
    auto nodes{graph["nodes"].toArray()};
    if (nodes.size() >= 64)
    {
        workspaceState.showIssue("The graph already has 64 steps.");
        return;
    }
    const Object node{stepNode(stepType, graph)};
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
    Object graph{workspaceState.activeGraph()};
    auto existingNodes{graph["nodes"].toArray()};
    if (existingNodes.size() <= 1 || findNode(graph, id).isEmpty())
        return;
    const QString issue{ambiguousNodeIssue(graph, {id})};
    if (!issue.isEmpty())
    {
        workspaceState.refuse(issue);
        return;
    }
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
    Object graph{workspaceState.activeGraph()};
    const QString ambiguity{ambiguousNodeIssue(
        graph, {from.value("node").toString(), to.value("node").toString(), previous.value("node").toString()})};
    if (!ambiguity.isEmpty())
    {
        workspaceState.refuse(ambiguity);
        return;
    }
    const detail::PortEndpoint source{detail::PortEndpoint::fromJson(from)};
    const detail::PortEndpoint target{detail::PortEndpoint::fromJson(to)};
    const detail::PortEndpoint oldTarget{detail::PortEndpoint::fromJson(previous)};
    Object savedTarget;
    Object savedEdge;
    qsizetype savedIndex{-1};
    Array edges;
    for (const QJsonValue& edgeValue : graph["edges"].toArray())
    {
        const auto edge{edgeValue.toObject()};
        const detail::GraphEdge identity{detail::GraphEdge::fromJson(edge)};
        const bool sameTarget{detail::sameEndpoint(identity.to, target)};
        const bool previousTarget{detail::sameEndpoint(identity.to, oldTarget)};
        if (!sameTarget && !previousTarget)
        {
            edges.append(edgeValue);
            continue;
        }
        if (sameTarget && savedTarget.isEmpty())
            savedTarget = edge["to"].toObject();
        if (detail::sameEndpoint(identity.from, source))
        {
            if (previousTarget)
                from = edge["from"].toObject();
            if (sameTarget && savedIndex < 0)
            {
                savedIndex = edges.size();
                savedEdge = edge;
            }
        }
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
        if (savedIndex >= 0)
            edges.insert(savedIndex, savedEdge);
        else
            edges.append(Object{{"from", from}, {"to", savedTarget.isEmpty() ? to : savedTarget}});
        graph["edges"] = edges;
    }
    editGraph(graph, workspaceState.projectState.workspace()["positions"].toObject(), to["node"].toString());
}

void WorkspaceEditing::setProject(Object next)
{
    if (next != workspaceState.projectState.project())
        publish(std::move(next));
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
    const bool on{workspaceState.useMode()};
    if (on == workspaceState.projectState.announcedUse)
        return;
    workspaceState.projectState.announcedUse = on;
    emit workspaceState.useModeChanged(on);
}

bool WorkspaceEditing::addGraph(Object graph)
{
    Object nextProject;
    try
    {
        nextProject = withGraph(workspaceState.projectState.project(), graph);
        nextProject = withWorkspace(nextProject, workspaceOf(nextProject)); // the new graph starts with a stored view
    }
    catch (const std::exception& e)
    {
        return workspaceState.refuse(QString::fromUtf8(e.what()));
    }
    workspaceState.history.switchGraph(activeGraph(workspaceState.projectState.project()), activeGraph(nextProject));
    present(std::move(nextProject));
    return true;
}

Object WorkspaceEditing::makeStarterGraph(QString id) const
{
    Object graph{{"schemaVersion", graphSchemaVersion}, {"id", std::move(id)}, {"nodes", Array{}}, {"edges", Array{}}};
    Object starter;
    for (const Step& step : workspaceState.registry.steps())
    {
        const Object node{stepNode(step.descriptor, graph)};
        if (node.isEmpty())
            continue;
        const auto optional{step.descriptor["optional"].toArray()};
        bool hasRequiredInputs{false};
        for (const QString& input : step.descriptor["inputs"].toObject().keys())
            hasRequiredInputs |= !optional.contains(input);
        if (starter.isEmpty() || !hasRequiredInputs)
            starter = node;
        if (!hasRequiredInputs)
            break;
    }
    if (starter.isEmpty())
        return {};
    graph["nodes"] = Array{starter};
    return graph;
}

bool WorkspaceEditing::addStarterGraph(QString id)
{
    Object graph{makeStarterGraph(std::move(id))};
    if (graph.isEmpty())
        return workspaceState.refuse("Register a step with an algorithm before adding a graph.");
    return addGraph(std::move(graph));
}

bool WorkspaceEditing::removeGraph(QString id)
{
    const Object& currentProject{workspaceState.projectState.project()};
    const QString current{activeGraph(currentProject)};
    Object nextProject;
    try
    {
        nextProject = withoutGraph(currentProject, id);
        if (id == current)
            nextProject = withWorkspace(nextProject, workspaceOf(nextProject));
    }
    catch (const std::exception& e)
    {
        return workspaceState.refuse(QString::fromUtf8(e.what()));
    }
    workspaceState.history.removeGraph(id, current, activeGraph(nextProject));
    if (id == current)
        present(std::move(nextProject));
    else
        setProject(std::move(nextProject));
    return true;
}
} // namespace smartflow
