#pragma once
#include "../workspaceChanges.h"
#include "gantt.h"
#include "inspection.h"
#include "workspaceComponents.h"
#include "workspaceDock.h"
#include "workspaceGraphPanel.h"
#include "workspaceToolbar.h"
#include "workspaceUse.h"
#include "workspaceViewer.h"
#include <QString>

QT_BEGIN_NAMESPACE
class QWidget;
QT_END_NAMESPACE

namespace smartflow
{
class WorkflowWorkspaceWidget;
class WorkspaceLogWidget;
struct WorkspaceState;

/// @brief Assembles the workspace controls and keeps them in step with workspace state.
class WorkspaceUi final
{
  public:
    WorkspaceUi(WorkspaceState& workspaceState, WorkflowWorkspaceWidget& workspaceWidget, QString viewerTitle);

    void build(QWidget& workspaceWidget, QWidget* viewer);
    bool selectFromHost(QString id);
    void refresh(WorkspaceChanges changes);
    void refreshRunState();
    void refreshProgress();
    void refreshMenus();
    void syncScheduling();
    // Replacement documents can reuse step and tool IDs. Drop old drafts before rebuilding their controls.
    void discardDrafts();
    void detach();

  private:
    void connectHistoryShortcuts(QWidget& workspaceWidget);
    void refreshViewer(const Object& snapshot);

    WorkspaceState& workspaceState;
    WorkspaceComponents componentsMenu;
    WorkspaceToolbar toolbar;
    WorkspaceGraphPanel pipelineGraphPanel;
    WorkspaceInspection stepInspectorPanel;
    WorkspaceUse usePanel;
    WorkspaceGantt executionGanttPanel;
    WorkspaceViewer viewerPanel;
    WorkspaceDock dock;
    WorkspaceLogWidget* logPanel{nullptr};
};
} // namespace smartflow
