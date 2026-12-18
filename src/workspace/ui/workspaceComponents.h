#pragma once
#include <smartflow/types.h>
#include <QList>
#include <QPointer>

QT_BEGIN_NAMESPACE
class QAction;
class QMenu;
class QDialog;
class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QTableWidget;
QT_END_NAMESPACE

namespace smartflow
{
struct WorkspaceState;
class WorkflowWorkspaceWidget;

/// @brief Builds component menus and dialogs.
class WorkspaceComponents
{
  public:
    WorkspaceComponents(WorkspaceState& workspaceState, WorkflowWorkspaceWidget& workspaceWidget);

    void build(QMenu& graphMenu);
    void setVisible(bool visible);
    void dismissDialog();
    void refreshComponents();

  private:
    void importComponent();
    void exportComponent(Object component);
    void openComponentDialog();
    void connectComponentDialog(QDialog* dialog, QLineEdit* title, QListWidget* steps,
                                const QList<QTableWidget*>& tables, QLabel* issue, QDialogButtonBox* buttons,
                                const Object& graph);

    WorkspaceState& workspaceState;
    WorkflowWorkspaceWidget& workspaceWidget;
    QMenu* menu{nullptr};
    QMenu* insertMenu{nullptr};
    QMenu* removeMenu{nullptr};
    QMenu* exportMenu{nullptr};
    QAction* expandAction{nullptr};
    QAction* updateAction{nullptr};
    QAction* copyAction{nullptr};
    QPointer<QDialog> componentDialog;
    Object componentsShown; // the library and selection the menus were made for
};
} // namespace smartflow
