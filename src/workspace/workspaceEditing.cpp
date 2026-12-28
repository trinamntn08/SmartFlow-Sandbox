#include "workspaceEditing.h"
#include "../flow/persistence/projectView.h"
#include "cardGeometry.h"
#include "graphEdits.h"
#include "workspaceHelpers.h"
#include "workspaceState.h"
#include "workspaceView.h"
#include <smartflow/workspaceData.h>
#include <smartflow/graphData.h>
#include <smartflow/stepRegistry.h>
#include <smartflow/project.h>
#include <QPointer>
#include <algorithm>
#include <utility>

namespace smartflow
{
namespace view_keys = detail::project_view;

WorkspaceEditing::WorkspaceEditing(WorkspaceState& workspaceState) : workspaceState(workspaceState) {}

void WorkspaceEditing::travel(WorkspaceHistory::Direction direction)
{
    const Object current{workspaceState.projectState.workspace()};
    Object destination{workspaceState.history.destination(current, direction)};
    if (destination.isEmpty())
        return;
    Object nextProject;
    QStringList notices;
    try
    {
        nextProject = prepareWorkspace(destination, {}, &notices);
    }
    catch (const std::exception& e)
    {
        workspaceState.refuse(QString::fromUtf8(e.what()));
        return;
    }
    workspaceState.history.advance(current, WorkspaceState::ProjectState::workspaceForProject(nextProject), direction);
    acceptWorkspace(std::move(nextProject), Change::Unrecorded, std::move(notices));
}

bool WorkspaceEditing::load(Object workflowData, const QString& openedPath)
{
    // A graph or workspace replaces only the active graph; a project replaces all graphs.
    Object nextProject;
    QStringList notices;
    const bool project{workflowData.contains("projectVersion")};
    try
    {
        if (project)
        {
            workflowData.remove("autosaveRevision");
            nextProject = detail::readProjectWithNotices(std::move(workflowData), true, &notices);
        }
        else
            nextProject = prepareWorkspace(readWorkspace(std::move(workflowData)), {}, &notices);
    }
    catch (const std::exception& e)
    {
        workspaceState.showIssue(QString::fromUtf8(e.what()));
        return false;
    }
    if (project)
    {
        workspaceState.history.clear();
        present(std::move(nextProject), std::move(notices), openedPath);
    }
    else
        acceptWorkspace(std::move(nextProject), Change::Load, std::move(notices), openedPath);
    return true;
}

Object WorkspaceEditing::prepareWorkflow(Object graph, QStringList* notices) const
{
    Object view{workspaceFor(std::move(graph))};
    const Object previous{workspaceState.projectState.workspace()};
    for (const char* key : {view_keys::panelsKey, view_keys::rowKey, view_keys::columnKey})
        view[key] = previous[key];
    return prepareWorkspace(view, {}, notices);
}

void WorkspaceEditing::loadWorkflow(Object graph)
{
    if (graph == workspaceState.activeGraph())
        return;
    Object nextProject;
    QStringList notices;
    try
    {
        nextProject = prepareWorkflow(std::move(graph), &notices);
    }
    catch (const std::exception& e)
    {
        workspaceState.showIssue(QString::fromUtf8(e.what()));
        return;
    }
    acceptWorkspace(std::move(nextProject), Change::Load, std::move(notices));
}

void WorkspaceEditing::importWorkflow(Object graph, const QString& name)
{
    QStringList notices;
    Object nextProject{prepareWorkflow(std::move(graph), &notices)};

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
    acceptWorkspace(std::move(nextProject), Change::Load, std::move(notices));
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
    QStringList notices;
    Object restored{detail::readProjectWithNotices(std::move(project), false, &notices)};
    publish(std::move(restored), Publication::Startup, std::move(notices));
}

// Shows a loaded project or another active graph. This is not an undo step.
void WorkspaceEditing::present(Object nextProject, QStringList notices, const QString& openedPath)
{
    workspaceState.execution.invalidate(true);
    // A replacement workspace can use the same graph/tool IDs. Drafts in its predecessor's controls
    // must not survive the transition or commit when those controls lose focus.
    const QPointer<WorkspaceState> alive{&workspaceState};
    emit workspaceState.workspaceAboutToBeReplaced();
    if (alive)
        publish(std::move(nextProject), Publication::Replacement, std::move(notices), openedPath);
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
    if (oldView.value(view_keys::selectionKey) != newView.value(view_keys::selectionKey))
        changes |= WorkspaceChange::Selection;
    if (oldView.value(view_keys::positionsKey) != newView.value(view_keys::positionsKey) ||
        oldView.value(view_keys::viewportKey) != newView.value(view_keys::viewportKey))
        changes |= WorkspaceChange::Canvas;
    if (oldView.value(view_keys::panelsKey) != newView.value(view_keys::panelsKey) ||
        oldView.value(view_keys::rowKey) != newView.value(view_keys::rowKey) ||
        oldView.value(view_keys::columnKey) != newView.value(view_keys::columnKey))
        changes |= WorkspaceChange::Panels;
    if (previous.value("components") != next.value("components"))
        changes |= WorkspaceChange::ComponentLibrary;
    if (graphIds(previous) != graphIds(next))
        changes |= WorkspaceChange::GraphList;
    if (oldView == newView && viewValue(previous, "use") != viewValue(next, "use"))
        changes |= WorkspaceChange::UseView;
    return changes;
}

void WorkspaceEditing::publish(Object nextProject, Publication publication, QStringList notices,
                               const QString& openedPath)
{
    Object& currentProject{workspaceState.projectState.projectData};
    const Object previousWorkspace{workspaceState.projectState.workspace()};
    const Object nextWorkspace{WorkspaceState::ProjectState::workspaceForProject(nextProject)};
    const bool projectChanged{currentProject != nextProject};
    const bool workspaceChanged{previousWorkspace != nextWorkspace};
    const bool replacement{publication == Publication::Replacement};
    const bool loadingDocument{replacement || publication == Publication::Reload};
    const bool resetNotices{publication != Publication::Edit || !notices.isEmpty() ||
                            previousWorkspace.value(view_keys::positionsKey) !=
                                nextWorkspace.value(view_keys::positionsKey) ||
                            currentProject.value("graphs") != nextProject.value("graphs") ||
                            currentProject.value("components") != nextProject.value("components")};
    QStringList& currentNotices{workspaceState.projectState.notices};
    const bool noticesChanged{resetNotices && currentNotices != notices};
    if (resetNotices)
        currentNotices = std::move(notices);
    const WorkspaceChanges changes{loadingDocument
                                       ? WorkspaceChanges{WorkspaceChange::Document}
                                       : changedViews(currentProject, nextProject, previousWorkspace, nextWorkspace)};
    const bool reportIssues{noticesChanged || changes != WorkspaceChanges{WorkspaceChange::GraphList}};
    if (projectChanged)
        currentProject = std::move(nextProject);
    if (publication == Publication::Startup)
        return;

    // A direct callback can publish a newer edit. It takes over the save and only the
    // notifications it changes, e.g. switching Use mode leaves a pending selection intact.
    if (projectChanged)
    {
        ++documentRevision;
        if (workspaceChanged)
            workspaceRevision = documentRevision;
        if (previousWorkspace.value(view_keys::selectionKey) != nextWorkspace.value(view_keys::selectionKey) ||
            (replacement && graphIdChanged(previousWorkspace, nextWorkspace)))
            selectionRevision = documentRevision;
    }
    const quint64 revision{documentRevision};
    if (loadingDocument)
        ++documentLoadSequence;
    const quint64 loadSequence{documentLoadSequence};
    const QPointer<WorkspaceState> alive{&workspaceState};
    // Publish the accepted origin before refreshing a custom Viewer that can open another file.
    if (!openedPath.isEmpty())
        emit workspaceState.documentOpened(openedPath, loadSequence);
    // A nested reload or replacement refreshes its own document, even if the contents match.
    if (alive && loadSequence == documentLoadSequence)
        emit alive->workspaceUpdated(changes);
    if (alive && revision == documentRevision && loadSequence == documentLoadSequence && reportIssues)
        alive->reportValidation();
    if (alive && projectChanged && revision == documentRevision)
        alive->storeRecovery();
    if (alive)
        alive->execution.announceRunInvalidation();
    if (!projectChanged)
        return;
    if (alive && replacement && revision == documentRevision)
        emit alive->projectChanged(alive->projectState.project());
    if (alive && revision == workspaceRevision)
        emit alive->workspaceChanged(nextWorkspace);
    if (alive && !replacement && revision == documentRevision)
        emit alive->projectChanged(alive->projectState.project());
    if (alive && revision == selectionRevision)
        emit alive->selectionChanged(nextWorkspace.value(view_keys::selectionKey).toString());
    if (alive && revision == documentRevision)
        announceUse();
}

bool WorkspaceEditing::applyView(Object next)
{
    return apply(std::move(next), Change::Unrecorded);
}

bool WorkspaceEditing::applyEdit(Object next, Object base, QString* refusal)
{
    return apply(std::move(next), Change::GraphEdit, std::move(base), refusal);
}

bool WorkspaceEditing::apply(Object next, Change change, Object base, QString* refusal)
{
    if (next == workspaceState.projectState.workspace() && base.isEmpty())
        return true;
    // Compose and validate the replacement before changing retained workspace widget state.
    Object nextProject;
    QStringList notices;
    try
    {
        nextProject = prepareWorkspace(next, base, &notices);
    }
    catch (const std::exception& e)
    {
        return workspaceState.refuse(QString::fromUtf8(e.what()), refusal);
    }
    acceptWorkspace(std::move(nextProject), change, std::move(notices));
    return true;
}

Object WorkspaceEditing::prepareWorkspace(const Object& workspace, const Object& base, QStringList* notices) const
{
    return detail::withWorkspaceNotices(base.isEmpty() ? workspaceState.projectState.project() : base, workspace,
                                        notices);
}

void WorkspaceEditing::acceptWorkspace(Object nextProject, Change change, QStringList notices,
                                       const QString& openedPath)
{
    const bool loading{change == Change::Load};
    const Object previous{workspaceState.projectState.workspace()};
    const Object nextWorkspace{WorkspaceState::ProjectState::workspaceForProject(nextProject)};
    if (change != Change::Unrecorded)
    {
        const WorkspaceHistory::Scope scope{loading ? WorkspaceHistory::Scope::WorkspaceLoad
                                                    : WorkspaceHistory::Scope::GraphEdit};
        workspaceState.history.record(previous, nextWorkspace, scope);
    }
    if (loading)
    {
        const QPointer<WorkspaceState> alive{&workspaceState};
        emit workspaceState.workspaceAboutToBeReplaced();
        if (!alive)
            return;
    }
    if (loading || previous.value("graph") != nextWorkspace.value("graph"))
        workspaceState.execution.invalidate(loading || graphIdChanged(previous, nextWorkspace));
    publish(std::move(nextProject), loading ? Publication::Reload : Publication::Edit, std::move(notices), openedPath);
}

bool WorkspaceEditing::selectNode(QString id)
{
    const Object graph{workspaceState.activeGraph()};
    if (id.isEmpty() || findNode(graph, id).isEmpty() || !ambiguousNodeIssue(graph, {id}).isEmpty())
        return false;
    return setSelection(std::move(id));
}

void WorkspaceEditing::requestSelection(QString id)
{
    setSelection(std::move(id));
}

bool WorkspaceEditing::setSelection(QString id)
{
    Object next{workspaceState.projectState.workspace()};
    next[view_keys::selectionKey] = id;
    return applyView(std::move(next));
}

void WorkspaceEditing::setView(QPointF offset, double scale)
{
    Object next{workspaceState.projectState.workspace()};
    next[view_keys::viewportKey] =
        workspace_view::viewportValue(offset, scale, next.value(view_keys::viewportKey).toObject());
    applyView(std::move(next));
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
    auto positions{next[view_keys::positionsKey].toObject()};
    if (!positions.contains(id))
        return;
    positions[id] = workspace_view::positionValue(point, positions.value(id).toObject());
    next[view_keys::positionsKey] = positions;
    applyEdit(std::move(next));
}

bool WorkspaceEditing::editGraph(Object graph, Object positions, QString selection)
{
    Object nextWorkspace{workspaceState.projectState.workspace()};
    nextWorkspace["graph"] = graph;
    nextWorkspace[view_keys::positionsKey] = positions;
    nextWorkspace[view_keys::selectionKey] = selection;
    return applyEdit(std::move(nextWorkspace));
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
    graph = graph_edits::replaceNode(std::move(graph), node);
    editGraph(graph, workspaceState.projectState.workspace()[view_keys::positionsKey].toObject(), id);
}

// A new node of a registered step with its first method and an ID the graph does not use yet.
Object WorkspaceEditing::stepNode(const Step& step, const Object& graph) const
{
    if (step.methods.isEmpty())
        return {};
    const Method& method{step.methods.first()};
    QString base{step.id};
    base.replace('.', '-');
    const QString id{unusedId(base, [&](const QString& candidate) { return !findNode(graph, candidate).isEmpty(); })};
    return {{"id", id},
            {"stepType", ref(step.id, step.version)},
            {"algorithm", ref(method.id, method.version)},
            {"params", defaults(method)}};
}

void WorkspaceEditing::addNode(Object stepType, std::optional<QPointF> position)
{
    Object graph{workspaceState.activeGraph()};
    if (graph.value("nodes").toArray().size() >= graphNodeLimit)
    {
        workspaceState.showIssue(QString("The graph already has %1 nodes.").arg(graphNodeLimit));
        return;
    }
    const Step* step{workspaceState.registry.step(stepType)};
    const Object node{step ? stepNode(*step, graph) : Object{}};
    if (node.isEmpty())
        return;
    const QString id{node.value("id").toString()};
    const Object view{workspaceState.projectState.workspace()};
    Object positions{workspace_view::positions(view)};
    if (!position)
    {
        const QPointF selected{workspace_view::position(positions, workspace_view::selection(view))};
        position =
            card::freeSpot(card::placed(workspaceState.registry, graph, positions),
                           selected + QPointF{0, card::rowStep}, {card::size(workspaceState.registry, graph, node)});
    }
    graph = graph_edits::appendNode(std::move(graph), node);
    positions[id] = workspace_view::positionValue(*position);
    editGraph(graph, positions, id);
}

void WorkspaceEditing::removeNode(QString id)
{
    Object graph{workspaceState.activeGraph()};
    if (graph.value("nodes").toArray().size() <= 1 || findNode(graph, id).isEmpty())
        return;
    const QString issue{ambiguousNodeIssue(graph, {id})};
    if (!issue.isEmpty())
    {
        workspaceState.refuse(issue);
        return;
    }
    graph = graph_edits::removeNode(std::move(graph), id);
    const Array nodes = graph.value("nodes").toArray();
    auto positions{workspaceState.projectState.workspace()[view_keys::positionsKey].toObject()};
    positions.remove(id);
    const QString selected{workspaceState.selectedNode()};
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
    const graph_edits::ConnectionEdit edit{
        graph_edits::connectPorts(std::move(graph), workspaceState.registry, std::move(from), to, previous)};
    if (!edit.issue.isEmpty())
    {
        workspaceState.showIssue(edit.issue);
        return;
    }
    editGraph(edit.graph, workspace_view::positions(workspaceState.projectState.workspace()),
              to.value("node").toString());
}

void WorkspaceEditing::setProject(Object next)
{
    if (next != workspaceState.projectState.project())
        acceptWorkspace(std::move(next), Change::Unrecorded);
}

void WorkspaceEditing::setUseMode(bool on)
{
    // A graph without a saved mode is in Build mode. Keep it that way instead of saving "build".
    if (on != workspaceState.useMode())
        setUse("mode", on ? "use" : "build");
}

void WorkspaceEditing::setUseTool(const QString& id)
{
    setUse("tool", id);
}

void WorkspaceEditing::setUseOutput(const QString& port)
{
    setUse("output", port);
}

void WorkspaceEditing::setUse(QString key, QJsonValue value)
{
    Object next{workspace_view::useSettings(workspaceState.projectState.project())};
    if (next.value(key) == value)
        return;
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

void WorkspaceEditing::adoptUseMode()
{
    announcedUse = workspaceState.useMode();
}

void WorkspaceEditing::announceUse()
{
    const bool on{workspaceState.useMode()};
    if (on == announcedUse)
        return;
    announcedUse = on;
    emit workspaceState.useModeChanged(on);
}

bool WorkspaceEditing::addGraph(Object graph)
{
    Object nextProject;
    QStringList notices;
    try
    {
        nextProject = detail::withGraphNotices(workspaceState.projectState.project(), graph, &notices);
        nextProject = withWorkspace(nextProject, workspaceOf(nextProject)); // the new graph starts with a stored view
    }
    catch (const std::exception& e)
    {
        return workspaceState.refuse(QString::fromUtf8(e.what()));
    }
    workspaceState.history.switchGraph(activeGraph(workspaceState.projectState.project()), activeGraph(nextProject));
    present(std::move(nextProject), std::move(notices));
    return true;
}

Object WorkspaceEditing::makeStarterGraph(QString id) const
{
    Object graph{{"schemaVersion", graphSchemaVersion}, {"id", std::move(id)}, {"nodes", Array{}}, {"edges", Array{}}};
    Object starter;
    for (const Step& step : workspaceState.registry.steps())
    {
        const Object node{stepNode(step, graph)};
        if (node.isEmpty())
            continue;
        const bool hasRequiredInputs{
            std::any_of(step.inputs.begin(), step.inputs.end(), [](const Port& input) { return !input.optional; })};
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
        return workspaceState.refuse("Register a step with a method before adding a graph.");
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
