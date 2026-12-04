#include "editorDocument.h"
#include <smartflow/document.h>
#include <smartflow/graph.h>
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

void Editor::State::travel(bool back)
{
    auto& from{back ? past : future};
    auto& to{back ? future : past};
    if (from.isEmpty())
        return;
    auto entry{from.takeLast()};
    to.append(historyEntry(doc));
    if (!apply(restoreEntry(doc, entry)))
    {
        to.removeLast();
        from.append(entry);
    }
}

bool Editor::State::load(Object input)
{
    try
    {
        // A graph or workspace replaces only the active graph; a project replaces all graphs.
        if (!input.contains("projectVersion"))
        {
            auto next{readWorkspace(input)};
            withWorkspace(project, next); // throws before anything changes when another graph has this ID
            if (useLive)
                *useLive = false;
            useShown = {};
            invalidate();
            inspectorGraph = {};
            apply(next, true);
            refresh();
            return true;
        }
        input.remove("autosaveRevision");
        auto next{readProject(input)};
        auto view{workspaceOf(next)};
        invalidate();
        past.clear();
        future.clear();
        parked.clear();
        present(next, view);
        return true;
    }
    catch (const std::exception& e)
    {
        showIssue(QString::fromUtf8(e.what()));
        return false;
    }
}

bool Editor::State::activate(QString id)
{
    Object next;
    Object view;
    try
    {
        next = withActiveGraph(project, id);
        view = workspaceOf(next);
    }
    catch (const std::exception& e)
    {
        showIssue(QString::fromUtf8(e.what()));
        return false;
    }
    auto current{activeGraph(project)};
    if (id == current)
        return true;
    // Each graph keeps its own undo history when the active graph changes.
    invalidate();
    parked[current] = {past, future};
    auto history{parked.take(id)};
    past = history.past;
    future = history.future;
    present(next, view);
    return true;
}

// Shows a loaded project or another active graph. This is not an undo step.
void Editor::State::present(Object nextProject, Object view)
{
    // A replacement document can use the same graph/tool IDs. Drafts in its predecessor's controls
    // must not survive the transition or commit when those controls lose focus.
    if (useLive)
        *useLive = false;
    useShown = {};
    auto old{doc};
    bool changed{project != nextProject};
    project = nextProject;
    doc = view;
    inspectorGraph = {};
    refresh();
    if (changed)
    {
        store();
        emit ui->projectChanged(project);
    }
    if (old != doc)
        emit ui->documentChanged(doc);
    if (old["selection"] != doc["selection"] || old["graph"].toObject()["id"] != doc["graph"].toObject()["id"])
        emit ui->selectionChanged(doc["selection"].toString());
    announceUse();
}

bool Editor::State::apply(Object next, bool history, Object base)
{
    if (next == doc && base.isEmpty())
        return true;
    // Compose and validate the replacement before changing retained editor state.
    Object composed;
    try
    {
        composed = withWorkspace(base.isEmpty() ? project : base, next);
    }
    catch (const std::exception& e)
    {
        return refuse(QString::fromUtf8(e.what()));
    }
    if (history)
    {
        past.append(historyEntry(doc));
        if (past.size() > 100)
            past.removeFirst();
        future.clear();
    }
    if (doc["graph"] != next["graph"])
        invalidate();
    // Publish the accepted document to views, recovery, and host listeners together.
    auto old{doc};
    doc = next;
    project = composed;
    refresh();
    store();
    emit ui->documentChanged(doc);
    emit ui->projectChanged(project);
    if (old["selection"] != doc["selection"])
        emit ui->selectionChanged(doc["selection"].toString());
    announceUse();
    return true;
}

void Editor::State::select(QString id)
{
    auto next{doc};
    next["selection"] = id;
    apply(next);
}

void Editor::State::setView(Object view)
{
    auto next{doc};
    next["viewport"] = view;
    apply(next);
}

bool Editor::State::editGraph(Object graph, Object positions, QString selection)
{
    auto nextWorkspace{doc};
    nextWorkspace["graph"] = graph;
    nextWorkspace["positions"] = positions;
    nextWorkspace["selection"] = selection;
    return apply(nextWorkspace, true);
}

void Editor::State::updateNode(Object node)
{
    auto graph{ui->graph()};
    auto nodes{graph["nodes"].toArray()};
    for (auto i{0}; i < nodes.size(); ++i)
        if (nodes[i].toObject()["id"] == node["id"])
            nodes[i] = node;
    graph["nodes"] = nodes;
    editGraph(graph, doc["positions"].toObject(), node["id"].toString());
}

// A new node of a registered step with its first algorithm and an ID the graph does not use yet.
Object Editor::State::stepNode(const Object& contract, const Object& graph) const
{
    auto* step{options.registry.step(contract)};
    if (!step || step->algorithms.isEmpty())
        return {};
    const auto algorithm{step->algorithms.first().descriptor};
    auto base{contract.value("id").toString().replace('.', '-')};
    auto id{base};
    for (int i{2}; !findNode(graph, id).isEmpty(); ++i)
        id = base + "-" + QString::number(i);
    return {{"id", id},
            {"contract", ref(contract.value("id").toString(), contract.value("version").toInt())},
            {"algorithm", ref(algorithm.value("id").toString(), algorithm.value("version").toInt())},
            {"params", defaults(algorithm)}};
}

void Editor::State::add(Object contract, QPointF position)
{
    auto graph{ui->graph()};
    auto nodes{graph["nodes"].toArray()};
    if (nodes.size() >= 64)
    {
        showIssue("The graph already has 64 steps.");
        return;
    }
    const auto node{stepNode(contract, graph)};
    if (node.isEmpty())
        return;
    auto id{node.value("id").toString()};
    nodes.append(node);
    graph["nodes"] = nodes;
    auto positions{doc["positions"].toObject()};
    positions[id] = Object{{"x", position.x()}, {"y", position.y()}};
    editGraph(graph, positions, id);
}

void Editor::State::erase(QString id)
{
    auto graph{ui->graph()};
    auto existingNodes{graph["nodes"].toArray()};
    if (existingNodes.size() <= 1 || findNode(graph, id).isEmpty())
        return;
    Array nodes;
    Array edges;
    for (auto value : existingNodes)
        if (value.toObject()["id"] != id)
            nodes.append(value);
    for (auto value : graph["edges"].toArray())
    {
        auto edge{value.toObject()};
        if (edge["from"].toObject()["node"] != id && edge["to"].toObject()["node"] != id)
            edges.append(edge);
    }
    graph["nodes"] = nodes;
    graph["edges"] = edges;
    auto positions{doc["positions"].toObject()};
    positions.remove(id);
    auto selected{doc["selection"].toString()};
    editGraph(graph, positions, selected == id ? nodes.first().toObject()["id"].toString() : selected);
}

void Editor::State::connectPorts(Object from, Object to, Object previous)
{
    auto graph{ui->graph()};
    Array edges;
    for (auto edgeValue : graph["edges"].toArray())
    {
        auto destination{edgeValue.toObject()["to"].toObject()};
        if (destination != to && destination != previous)
            edges.append(edgeValue);
    }
    graph["edges"] = edges;
    if (!from.isEmpty())
    {
        auto issue{wireIssue(graph, options.registry, from, to)};
        if (!issue.isEmpty())
        {
            showIssue(issue);
            return;
        }
        if (edges.size() >= 256)
        {
            showIssue("Connection limit reached.");
            return;
        }
        edges.append(Object{{"from", from}, {"to", to}});
        graph["edges"] = edges;
    }
    editGraph(graph, doc["positions"].toObject(), to["node"].toString());
}

void Editor::State::setProject(Object next)
{
    if (next == project)
        return;
    project = next;
    refresh();
    store();
    emit ui->projectChanged(project);
    announceUse();
}

void Editor::State::setUse(QString key, QJsonValue value)
{
    // Read through a constant object: what else the view keeps under "use" stays as it is.
    const auto saved{viewValue(project, "use").toObject()};
    if (saved.value(key) == value)
        return;
    auto next{saved};
    next[key] = value;
    try
    {
        setProject(withViewValue(project, "use", next));
    }
    catch (const std::exception& e)
    {
        refuse(QString::fromUtf8(e.what()));
    }
}

void Editor::State::announceUse()
{
    bool on{ui->useMode()};
    if (on == announcedUse)
        return;
    announcedUse = on;
    emit ui->useModeChanged(on);
}

bool Editor::State::addGraph(Object graph)
{
    Object next;
    Object view;
    try
    {
        next = withGraph(project, graph);
        view = workspaceOf(next);
        next = withWorkspace(next, view); // the new graph starts with a stored view, like a loaded one
    }
    catch (const std::exception& e)
    {
        return refuse(QString::fromUtf8(e.what()));
    }
    invalidate();
    parked[activeGraph(project)] = {past, future};
    past.clear();
    future.clear();
    present(next, view);
    return true;
}

bool Editor::State::removeGraph(QString id)
{
    Object next;
    Object view;
    try
    {
        next = withoutGraph(project, id);
        view = workspaceOf(next);
    }
    catch (const std::exception& e)
    {
        return refuse(QString::fromUtf8(e.what()));
    }
    invalidate();
    if (id == activeGraph(project))
    {
        auto history{parked.take(activeGraph(next))};
        past = history.past;
        future = history.future;
    }
    else
        parked.remove(id);
    present(next, view);
    return true;
}
} // namespace smartflow
