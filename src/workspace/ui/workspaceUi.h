#pragma once
#include "../workspaceChanges.h"
#include "workspaceComponentsMenu.h"
#include "workspaceDock.h"
#include "workspaceGanttPanel.h"
#include "workspaceGraphPanel.h"
#include "workspaceInspectorPanel.h"
#include "workspaceToolbar.h"
#include "workspaceUsePanel.h"
#include "workspaceViewerPanel.h"
#include <QString>

QT_BEGIN_NAMESPACE
class QWidget;
QT_END_NAMESPACE

namespace smartflow
{
class WorkspaceLogWidget;
struct WorkspaceState;

/// @brief Assembles the workspace controls and keeps them in step with workspace state.
class WorkspaceUi final
{
  public:
    WorkspaceUi(WorkspaceState& workspaceState, QWidget& workspaceWidget, QString viewerTitle);

    void build(QWidget* viewer);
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
    void connectHistoryShortcuts();
    void refreshViewer(const Object& snapshot);

    WorkspaceState& workspaceState;
    QWidget& workspaceWidget;
    WorkspaceComponentsMenu componentsMenu;
    WorkspaceToolbar toolbar;
    WorkspaceGraphPanel graphPanel;
    WorkspaceInspectorPanel inspectorPanel;
    WorkspaceUsePanel usePanel;
    WorkspaceGanttPanel ganttPanel;
    WorkspaceViewerPanel viewerPanel;
    WorkspaceDock dock;
    WorkspaceLogWidget* logPanel{nullptr};
};
} // namespace smartflow
