#pragma once
#include <QtCore/qglobal.h>

QT_BEGIN_NAMESPACE
class QHBoxLayout;
class QVBoxLayout;
QT_END_NAMESPACE

namespace smartflow
{
struct WorkspaceState;

/// @brief Builds and refreshes the workspace shell, menus, and panels.
class WorkspaceLayout
{
  public:
    explicit WorkspaceLayout(WorkspaceState& workspaceState);

    void build();
    void refresh();
    void refreshMenus();
    void syncScheduling();

  private:
    void buildHeader(QVBoxLayout* root);
    void buildRunSettings(QHBoxLayout* header);
    void buildDock(QVBoxLayout* root);
    void buildGraph();
    void layoutDock();
    void arrange();
    void newGraph();

    WorkspaceState& workspaceState;
};
} // namespace smartflow
