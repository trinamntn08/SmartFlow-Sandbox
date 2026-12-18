#pragma once
#include <QtCore/QtGlobal>

QT_BEGIN_NAMESPACE
class QLabel;
class QTreeWidget;
class QWidget;
class QPushButton;
QT_END_NAMESPACE

namespace smartflow
{
struct WorkspaceState;
class WorkflowWorkspaceWidget;

/// @brief Builds and refreshes the execution timeline.
class WorkspaceGantt
{
  public:
    WorkspaceGantt(WorkspaceState& workspaceState, WorkflowWorkspaceWidget& workspaceWidget);

    QWidget& build();
    void refreshGantt();
    void refreshSelection();
    void refreshLayout();

  private:
    void connectZoomButton(QPushButton* button, double factor);
    void connectRowSelection();

    WorkspaceState& workspaceState;
    WorkflowWorkspaceWidget& workspaceWidget;
    QWidget* tools{nullptr};
    QTreeWidget* tree{nullptr};
    QLabel* empty{nullptr};
    double timelineZoom{1};
};
} // namespace smartflow
