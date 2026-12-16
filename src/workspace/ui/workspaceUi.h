#pragma once
#include "../workspaceChanges.h"
#include "gantt.h"
#include "inspection.h"
#include "workspaceComponents.h"
#include "workspaceLayout.h"
#include "workspaceUse.h"
#include <QMap>
#include <QPointer>
#include <QString>

QT_BEGIN_NAMESPACE
class QAction;
class QActionGroup;
class QCheckBox;
class QComboBox;
class QDialog;
class QLabel;
class QMenu;
class QPushButton;
class QScrollArea;
class QSpinBox;
class QTreeWidget;
class QWidget;
QT_END_NAMESPACE

namespace smartflow
{
class CanvasWidget;
class WorkflowWorkspaceWidget;
struct WorkspaceState;

/// @brief References the editor's Qt controls. What they display is tracked by the collaborator that
/// fills them.
struct WorkspaceWidgets
{
    QWidget* hostViewer{nullptr};
    QWidget* hostResults{nullptr};

    // Header and run settings
    QLabel* banner{nullptr};
    QLabel* status{nullptr};
    QPushButton* runButton{nullptr};
    QComboBox* modeSelector{nullptr};
    QPushButton* runSettingsButton{nullptr};
    QWidget* runSettings{nullptr};
    QComboBox* modeBox{nullptr};
    QSpinBox* threadBox{nullptr};
    QLabel* threadLabel{nullptr};
    QCheckBox* liveBox{nullptr};

    // File, graph, workflow, and component menus
    QPushButton* graphButton{nullptr};
    QMenu* files{nullptr};
    QMenu* flows{nullptr};
    QMenu* graphs{nullptr};
    QMenu* graphChoices{nullptr};
    QMenu* componentMenu{nullptr};
    QActionGroup* graphGroup{nullptr};
    QAction* workflowSeparator{nullptr};
    QList<QAction*> workflowActions;
    QAction* newGraphAction{nullptr};
    QAction* removeGraphAction{nullptr};
    QMenu* insertMenu{nullptr};
    QMenu* removeMenu{nullptr};
    QMenu* exportMenu{nullptr};
    QAction* expandAction{nullptr};
    QAction* updateAction{nullptr};
    QAction* copyAction{nullptr};
    QPointer<QDialog> componentDialog;

    // Canvas, dock, and output panels
    CanvasWidget* canvas{nullptr};
    QComboBox* choices{nullptr};
    QLabel* zoomLabel{nullptr};
    QPushButton* undoButton{nullptr};
    QPushButton* redoButton{nullptr};
    QWidget* dock{nullptr};
    QWidget* graphPanel{nullptr};
    QLabel* defaultViewer{nullptr};
    QLabel* defaultResults{nullptr};
    QMap<QString, QWidget*> contents;
    QMap<QString, QWidget*> frames;
    QList<QWidget*> handles;

    // Inspector and execution timeline
    QScrollArea* inspector{nullptr};
    QLabel* inspectReport{nullptr};
    QWidget* ganttPanel{nullptr};
    QTreeWidget* gantt{nullptr};
    QLabel* ganttEmpty{nullptr};

    // Use mode: one instance of the active graph as a tool. What the graph's view saves under "use"
    // decides what is shown; the widgets follow it in refreshUse.
    QComboBox* useTool{nullptr};
    QComboBox* useOutput{nullptr};
    QWidget* usePanel{nullptr};
    QWidget* useBody{nullptr};
    QWidget* useControls{nullptr};
    QLabel* useEmpty{nullptr};
    QLabel* useResult{nullptr};
    QLabel* useProgress{nullptr};
    QLabel* useIssue{nullptr};
    QPushButton* useUndo{nullptr};
    QPushButton* useRedo{nullptr};
};

/// @brief Builds the editor's widgets and keeps them in step with the workspace state.
class WorkspaceUi final
{
  public:
    WorkspaceUi(WorkspaceState& workspaceState, WorkflowWorkspaceWidget& editor, QString viewerTitle, QWidget* viewer,
                QWidget* results);

    void refresh(WorkspaceChanges changes);
    void refreshRunState();
    void refreshProgress();
    void refreshMenus();
    void syncScheduling();
    void showIssue(const QString& message);
    void showRecoveryIssue(const QString& message);
    // Replacement documents can reuse step and tool IDs. Drop old drafts before rebuilding their controls.
    void discardDrafts();
    void detach();

    WorkspaceState& workspaceState;
    WorkflowWorkspaceWidget& editor; // parent and connection context for the controls
    WorkspaceWidgets widgets;
    WorkspaceLayout layout;
    WorkspaceComponents componentsMenu;
    WorkspaceUse use;
    WorkspaceInspection inspection;
    WorkspaceGantt gantt;

  private:
    void refreshBanner();
    QString currentIssue;
    QString recoveryIssue;
};
} // namespace smartflow
