#pragma once
#include <smartflow/types.h>
#include <QPointF>

namespace smartflow
{
struct WorkspaceState;

/// @brief A project and its active workspace, prepared for publication together.
struct WorkspaceDocument
{
    Object project;
    Object workspace;
};

/// @brief Applies graph and project edits and manages graph history.
class WorkspaceEditing
{
  public:
    explicit WorkspaceEditing(WorkspaceState& workspaceState);

    void travel(bool back);
    bool load(Object workflowData);
    void importWorkflow(Object graph, const QString& name);
    bool activate(QString graphId);
    void restore(Object project); // startup, before the views are built
    bool apply(Object next, bool history = false, Object base = {}, QString* refusal = nullptr);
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
    enum class Publication
    {
        Edit,
        Reload,
        Replacement,
        Startup
    };

    WorkspaceDocument prepareWorkspace(Object next, const Object& base = {}) const;
    void acceptWorkspace(WorkspaceDocument next, bool history, bool loading = false);
    void present(WorkspaceDocument next, bool replacingGraph = true);
    void publish(WorkspaceDocument next, Publication publication = Publication::Edit);

    WorkspaceState& workspaceState;
    quint64 documentRevision{0};
    quint64 projectRevision{0};
    quint64 workspaceRevision{0};
    quint64 selectionRevision{0};
};
} // namespace smartflow
