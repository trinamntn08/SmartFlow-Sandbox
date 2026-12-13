#pragma once
#include <smartflow/types.h>
#include <QMap>
#include <QString>

QT_BEGIN_NAMESPACE
class QHBoxLayout;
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
    WorkspaceLayout(WorkspaceState& workspaceState, WorkspaceUi& workspaceUi, QString viewerTitle);

    void build();
    void refreshPanels();
    void refreshZoom();
    void refreshRunButton(const QString& issue);
    void refreshMenus();
    void syncScheduling();

  private:
    void buildHeader(QVBoxLayout* root);
    void buildRunSettings(QHBoxLayout* header);
    void buildDock(QVBoxLayout* root);
    void buildGraph();
    void layoutDock();
    void newGraph();
    void openFile(bool any);
    void exportFile(bool workspace);
    void saveProject();

    WorkspaceState& workspaceState;
    WorkspaceUi& workspaceUi;
    QString viewerTitle;
    QMap<QString, QString> titles; // panel titles by panel ID
    Array shown;                   // the panels on screen, in their order
    Array arranged;                // the panel arrangement already applied to the dock
    bool arrangedUse{false};
    QMap<QString, Object> workflowsShown; // the presets and named workflows in the Workflows menu
};
} // namespace smartflow
