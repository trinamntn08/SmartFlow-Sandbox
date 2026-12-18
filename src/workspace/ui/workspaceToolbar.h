#pragma once
#include "workspaceRunSettings.h"
#include <smartflow/types.h>
#include <QList>
#include <QMap>
#include <QString>

QT_BEGIN_NAMESPACE
class QAction;
class QActionGroup;
class QComboBox;
class QLabel;
class QMenu;
class QPushButton;
class QVBoxLayout;
QT_END_NAMESPACE

namespace smartflow
{
class WorkflowWorkspaceWidget;
class WorkspaceComponents;
struct WorkspaceState;

/// @brief Builds and updates the workspace toolbar, including file and graph menus and run controls.
class WorkspaceToolbar
{
  public:
    WorkspaceToolbar(WorkspaceState& workspaceState, WorkflowWorkspaceWidget& workspaceWidget,
                     WorkspaceComponents& components);

    void build(QVBoxLayout* root);
    void refreshGraphMenu();
    void refreshMenus();
    void refreshMode(bool use);
    void refreshRunButton(const QString& issue);
    void refreshStatus(const Object& snapshot);
    void syncScheduling();
    void silence();

  private:
    void buildFileMenu(QPushButton& fileButton);
    void connectFileMenu(QMenu* menu, QAction* diagnostics);
    void connectModeSelector();
    void connectWorkflowAction(QAction* item, const Object& graph);
    void newGraph();
    void openFile(bool any);
    void exportFile(bool workspace);
    void saveProject();

    WorkspaceState& workspaceState;
    WorkflowWorkspaceWidget& workspaceWidget;
    WorkspaceComponents& components;
    WorkspaceRunSettings runSettings;
    QPushButton* graphButton{nullptr};
    QMenu* flows{nullptr};
    QMenu* graphChoices{nullptr};
    QActionGroup* graphGroup{nullptr};
    QAction* workflowSeparator{nullptr};
    QList<QAction*> workflowActions;
    QAction* newGraphAction{nullptr};
    QAction* removeGraphAction{nullptr};
    QComboBox* modeSelector{nullptr};
    QLabel* status{nullptr};
    QPushButton* runButton{nullptr};
    QMap<QString, Object> workflowsShown;
};
} // namespace smartflow
