#pragma once
#include <smartflow/types.h>
#include <functional>

QT_BEGIN_NAMESPACE
class QComboBox;
class QLabel;
class QPushButton;
class QToolButton;
class QWidget;
QT_END_NAMESPACE

namespace smartflow
{
class CanvasWidget;
class WorkflowWorkspaceWidget;
struct ViewerPort;
struct WorkspaceState;

/// @brief Builds the graph canvas and its step, history, and viewport controls.
class WorkspaceGraphPanel
{
  public:
    WorkspaceGraphPanel(WorkspaceState& workspaceState, WorkflowWorkspaceWidget& workspaceWidget);

    QWidget& build(std::function<void(const ViewerPort&)> viewPort = {},
                   std::function<bool(const QString&, const ViewerPort&)> isViewingPort = {});
    void refreshZoom();
    void refreshCanvas(bool documentChanged, bool viewChanged);
    void refreshHistory(bool canUndo, bool canRedo);
    void refreshProgress(const Object& reports);
    void resetInteraction();

  private:
    void connectStepChooser(QComboBox* choices, QPushButton* addButton);
    void connectZoomButton(QToolButton* zoom, double factor);

    WorkspaceState& workspaceState;
    WorkflowWorkspaceWidget& workspaceWidget;
    CanvasWidget* canvas{nullptr};
    QLabel* zoomLabel{nullptr};
    QPushButton* undoButton{nullptr};
    QPushButton* redoButton{nullptr};
};
} // namespace smartflow
