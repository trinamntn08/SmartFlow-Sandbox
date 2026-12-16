#include "workspaceHistory.h"
#include <smartflow/graphData.h>
#include <utility>

namespace smartflow
{
bool WorkspaceHistory::Entry::applies(const Object& workspace, const QString& key) const
{
    // Layout belongs to all graphs. A more recent change to this field wins.
    return !expectedLayout.contains(key) || workspace.value(key) == expectedLayout.value(key);
}

bool WorkspaceHistory::canUndo() const
{
    return !active.undo.isEmpty();
}

bool WorkspaceHistory::canRedo() const
{
    return !active.redo.isEmpty();
}

void WorkspaceHistory::record(const Object& previous, const Object& next, Scope scope)
{
    Entry change;
    change.scope = scope;
    for (const char* key : {"graph", "positions"})
        if (previous[key] != next[key])
            change.fields[key] = previous[key];
    if (scope == Scope::WorkspaceLoad)
    {
        for (const char* key : {"selection", "viewport"})
            if (previous[key] != next[key])
                change.fields[key] = previous[key];
        for (const char* key : {"panels", "row", "column"})
            if (previous[key] != next[key])
            {
                change.fields[key] = previous[key];
                change.expectedLayout[key] = next[key];
            }
    }
    if (change.fields.isEmpty())
        return;
    active.undo.append(std::move(change));
    if (active.undo.size() > 100)
        active.undo.removeFirst();
    active.redo.clear();
}

Object WorkspaceHistory::destination(const Object& workspace, Direction direction) const
{
    const QList<Entry>& entries{direction == Direction::Undo ? active.undo : active.redo};
    if (entries.isEmpty())
        return {};
    const Entry& saved{entries.last()};
    Object next{workspace};
    for (auto field{saved.fields.constBegin()}; field != saved.fields.constEnd(); ++field)
        if (saved.applies(workspace, field.key()))
            next[field.key()] = field.value();
    if (saved.scope == Scope::GraphEdit ||
        (saved.fields.contains("graph") && !saved.fields.contains("selection") && !next["selection"].isNull()))
    {
        const auto graph{next["graph"].toObject()};
        if (findNode(graph, next["selection"].toString()).isEmpty())
            next["selection"] = graph["nodes"].toArray().first().toObject()["id"];
    }
    return next;
}

void WorkspaceHistory::advance(const Object& previous, const Object& next, Direction direction)
{
    QList<Entry>& from{direction == Direction::Undo ? active.undo : active.redo};
    QList<Entry>& to{direction == Direction::Undo ? active.redo : active.undo};
    const Entry applied{from.takeLast()};
    Entry inverse;
    inverse.scope = applied.scope;
    for (const QString& key : applied.fields.keys())
        if (previous[key] != next[key])
        {
            inverse.fields[key] = previous[key];
            if (applied.expectedLayout.contains(key))
                inverse.expectedLayout[key] = next[key];
        }
    if (!inverse.fields.isEmpty())
        to.append(std::move(inverse));
}

void WorkspaceHistory::switchGraph(const QString& previous, const QString& next)
{
    inactive[previous] = std::move(active);
    active = inactive.take(next);
}

void WorkspaceHistory::removeGraph(const QString& removed, const QString& current, const QString& next)
{
    if (removed == current)
        active = inactive.take(next);
    else
        inactive.remove(removed);
}

void WorkspaceHistory::clear()
{
    active = {};
    inactive.clear();
}
} // namespace smartflow
