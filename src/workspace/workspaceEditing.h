#pragma once
#include "workspaceHistory.h"
#include <smartflow/types.h>
#include <QPointF>
#include <QStringList>
#include <optional>

namespace smartflow
{
struct Step;
struct WorkspaceState;

/// @brief Applies graph and project edits and manages graph history.
class WorkspaceEditing
{
  public:
    explicit WorkspaceEditing(WorkspaceState& workspaceState);

    void travel(WorkspaceHistory::Direction direction);
    bool load(Object workflowData, const QString& openedPath = {});
    void loadWorkflow(Object graph);
    void importWorkflow(Object graph, const QString& name);
    bool activate(QString graphId);
    void restore(Object project); // startup, before the views are built
    bool applyView(Object next);
    bool applyEdit(Object next, Object base = {}, QString* refusal = nullptr);
    bool selectNode(QString id);
    void select(QString id);
    void setView(QPointF offset, double scale);
    void moveNode(QString id, QPointF point);
    bool editGraph(Object graph, Object positions, QString selection);
    void updateNode(Object);
    void add(Object stepType, std::optional<QPointF> position = std::nullopt);
    void erase(QString);
    void connectPorts(Object, Object, Object);
    void setProject(Object next); // a change outside the graphs; not an undo step
    void setBuildMode();
    void setUseMode();
    void setUseTool(const QString& id);
    void setUseOutput(const QString& port);
    void adoptUseMode();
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

    Object prepareWorkspace(const Object& workspace, const Object& base, QStringList* notices) const;
    Object prepareWorkflow(Object graph, QStringList* notices) const;
    Object stepNode(const Step& step, const Object& graph) const;
    Object makeStarterGraph(QString id) const;
    bool apply(Object next, bool history, Object base = {}, QString* refusal = nullptr);
    void acceptWorkspace(Object nextProject, bool history, bool loading = false, QStringList notices = {},
                         const QString& openedPath = {});
    void present(Object nextProject, QStringList notices = {}, const QString& openedPath = {});
    void publish(Object nextProject, Publication publication = Publication::Edit, QStringList notices = {},
                 const QString& openedPath = {});
    bool setSelection(QString id);
    void setUse(QString key, QJsonValue value);
    void announceUse();

    WorkspaceState& workspaceState;
    bool announcedUse{false};
    quint64 documentRevision{0};
    quint64 workspaceRevision{0};
    quint64 selectionRevision{0};
    quint64 documentLoadSequence{0};
};
} // namespace smartflow
