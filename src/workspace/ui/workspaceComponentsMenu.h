#pragma once
#include "workspaceFileDialogs.h"
#include <smartflow/types.h>
#include <QList>
#include <QPointer>

QT_BEGIN_NAMESPACE
class QAction;
class QMenu;
class QWidget;
QT_END_NAMESPACE

namespace smartflow
{
struct WorkspaceState;
class ComponentDialog;

/// @brief Builds component menus and dialogs.
class WorkspaceComponentsMenu
{
  public:
    WorkspaceComponentsMenu(WorkspaceState& workspaceState, QWidget& workspaceWidget);

    void build(QMenu& graphMenu);
    void setVisible(bool visible);
    void dismissDialog();
    void refreshComponents();

  private:
    void openComponentDialog();

    WorkspaceState& workspaceState;
    QWidget& workspaceWidget;
    WorkspaceFileDialogs fileDialogs;
    QMenu* menu{nullptr};
    QMenu* insertMenu{nullptr};
    QMenu* removeMenu{nullptr};
    QMenu* exportMenu{nullptr};
    QAction* expandAction{nullptr};
    QAction* updateAction{nullptr};
    QAction* copyAction{nullptr};
    QPointer<ComponentDialog> componentDialog;
    Object componentsShown; // the library and selection the menus were made for
};
} // namespace smartflow
