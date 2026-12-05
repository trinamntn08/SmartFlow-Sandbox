#pragma once
#include <smartflow/types.h>
#include <QPointF>

namespace smartflow
{
struct WorkspaceState;

/// @brief Applies graph and project edits and manages graph history.
class WorkspaceEditing
{
  public:
    explicit WorkspaceEditing(WorkspaceState& workspaceState);

    void travel(bool back);
    bool load(Object workflowData);
    bool activate(QString graphId);
    void present(Object nextProject, Object view);
    bool apply(Object next, bool history = false, Object base = {});
    void select(QString);
    void setView(Object);
    bool editGraph(Object graph, Object positions, QString selection);
    void updateNode(Object);
    Object stepNode(const Object& contract, const Object& graph) const; // empty without an algorithm
    void add(Object, QPointF);
    void erase(QString);
    void connectPorts(Object, Object, Object);
    void setProject(Object next); // a change outside the graphs; not an undo step
    void setUse(QString key, QJsonValue value);
    void announceUse(); // emits useModeChanged when the mode is not the announced one
    bool addGraph(Object graph);
    bool removeGraph(QString graphId);

  private:
    WorkspaceState& workspaceState;
};
} // namespace smartflow
