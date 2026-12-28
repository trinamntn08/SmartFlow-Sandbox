#pragma once
#include "workspaceFileDialogs.h"
#include "workspaceRunSettings.h"
#include <smartflow/types.h>
#include <QList>
#include <QMap>
#include <QMetaObject>
#include <QPointer>
#include <QString>

QT_BEGIN_NAMESPACE
class QAction;
class QActionGroup;
class QComboBox;
class QHBoxLayout;
class QLabel;
class QMenu;
class QPushButton;
class QVBoxLayout;
class QWidget;
QT_END_NAMESPACE

namespace smartflow
{
class ToolbarRow;
class WorkspaceComponentsMenu;
template <class Control> class HostSafe;
struct WorkspaceState;

/// @brief Builds and updates the workspace toolbar, including file and graph menus and run controls.
class WorkspaceToolbar
{
  public:
    WorkspaceToolbar(WorkspaceState& workspaceState, QWidget& workspaceWidget, WorkspaceComponentsMenu& components);

    void build(QVBoxLayout* root, QPushButton& logButton);
    void refreshGraphMenu();
    void refreshMenus();
    void refreshMode(bool use);
    void refreshRunButton(bool ready);
    void refreshStatus(const Object& snapshot);
    void syncScheduling();
    void silence();

  private:
    void buildModeSelector();
    void buildFileMenu(QPushButton& fileButton);
    void buildGraphMenu(QHBoxLayout* header);
    void buildRunControls(ToolbarRow& toolbar, QPushButton& logButton);
    void connectFileMenu(QMenu* menu, QAction* diagnostics);
    void connectModeSelector();
    void connectFocus();
    void connectWorkflowAction(QAction* item, const Object& graph);
    void newGraph();

    WorkspaceState& workspaceState;
    QWidget& workspaceWidget;
    WorkspaceComponentsMenu& components;
    WorkspaceFileDialogs fileDialogs;
    WorkspaceRunSettings runSettings;
    QPushButton* graphButton{nullptr};
    QMenu* workflowMenu{nullptr};
    QMenu* graphChoices{nullptr};
    QActionGroup* graphGroup{nullptr};
    QAction* workflowSeparator{nullptr};
    QList<QAction*> workflowActions;
    QAction* newGraphAction{nullptr};
    QAction* removeGraphAction{nullptr};
    HostSafe<QComboBox>* modeSelector{nullptr};
    QLabel* status{nullptr};
    QPushButton* runButton{nullptr};
    QPointer<QWidget> focusDuringCancel; // where Qt has moved the focus of the disabled run button
    QMetaObject::Connection focusWatch;
    QMap<QString, Object> workflowsShown;
};
} // namespace smartflow
