#pragma once
#include <smartflow/types.h>
#include <QMap>
#include <QString>

QT_BEGIN_NAMESPACE
class QVBoxLayout;
QT_END_NAMESPACE

namespace smartflow
{
struct WorkspaceState;
class WorkspaceUi;

/// @brief Builds and refreshes the workspace shell, menus, and panels.
class WorkspaceLayout
{
  public:
    WorkspaceLayout(WorkspaceState& workspaceState, WorkspaceUi& workspaceUi);

    void build();
    void refreshZoom();
    void refreshRunButton(const QString& issue);
    void refreshMenus();
    void refreshGraphMenu();

  private:
    void buildHeader(QVBoxLayout* root);
    void buildGraph();
    void newGraph();
    void openFile(bool any);
    void exportFile(bool workspace);
    void saveProject();

    WorkspaceState& workspaceState;
    WorkspaceUi& workspaceUi;
    QMap<QString, Object> workflowsShown; // the presets and named workflows in the Workflows menu
};
} // namespace smartflow
