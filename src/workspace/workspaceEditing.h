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
    void loadWorkflow(Object graph);
    void importWorkflow(Object graph, const QString& name);
    bool activate(QString graphId);
    void restore(Object project); // startup, before the views are built
    bool apply(Object next, bool history = false, Object base = {}, QString* refusal = nullptr);
    void select(QString);
    void setView(QPointF offset, double scale);
    void moveNode(QString id, QPointF point);
    bool editGraph(Object graph, Object positions, QString selection);
    void updateNode(Object);
    void add(Object, QPointF);
    void erase(QString);
    void connectPorts(Object, Object, Object);
    void setProject(Object next); // a change outside the graphs; not an undo step
    void setUse(QString key, QJsonValue value);
    void announceUse(); // emits useModeChanged when the mode is not the announced one
    bool addGraph(Object graph);
    bool addStarterGraph(QString id);
    bool removeGraph(QString graphId);

  private:
    enum class Publication
    {
        Edit,
        Reload,
        Replacement,
        Startup
    };

    Object prepareWorkspace(const Object& workspace, const Object& base = {}) const;
    Object prepareWorkflow(Object graph) const;
    Object stepNode(const Object& stepType, const Object& graph) const;
    Object makeStarterGraph(QString id) const;
    void acceptWorkspace(Object nextProject, bool history, bool loading = false);
    void present(Object nextProject);
    void publish(Object nextProject, Publication publication = Publication::Edit);

    WorkspaceState& workspaceState;
    quint64 documentRevision{0};
    quint64 workspaceRevision{0};
    quint64 selectionRevision{0};
};
} // namespace smartflow
