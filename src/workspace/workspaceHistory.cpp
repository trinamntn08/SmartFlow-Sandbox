#include "workspaceHistory.h"
#include <smartflow/graphData.h>
#include <utility>

namespace smartflow
{
static Object entry(const Object& workspace)
{
    return {{"graph", workspace["graph"]}, {"positions", workspace["positions"]}};
}

bool WorkspaceHistory::canUndo() const
{
    return !active.undo.isEmpty();
}

bool WorkspaceHistory::canRedo() const
{
    return !active.redo.isEmpty();
}

void WorkspaceHistory::record(const Object& workspace)
{
    active.undo.append(entry(workspace));
    if (active.undo.size() > 100)
        active.undo.removeFirst();
    active.redo.clear();
}

Object WorkspaceHistory::destination(const Object& workspace, Direction direction) const
{
    const QList<Object>& entries{direction == Direction::Undo ? active.undo : active.redo};
    if (entries.isEmpty())
        return {};
    const Object& saved{entries.last()};
    Object next{workspace};
    next["graph"] = saved["graph"];
    next["positions"] = saved["positions"];
    const auto graph{saved["graph"].toObject()};
    if (findNode(graph, workspace["selection"].toString()).isEmpty())
        next["selection"] = graph["nodes"].toArray().first().toObject()["id"];
    return next;
}

void WorkspaceHistory::advance(const Object& workspace, Direction direction)
{
    QList<Object>& from{direction == Direction::Undo ? active.undo : active.redo};
    QList<Object>& to{direction == Direction::Undo ? active.redo : active.undo};
    to.append(entry(workspace));
    from.removeLast();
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
