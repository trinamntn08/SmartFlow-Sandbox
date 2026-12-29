#pragma once
#include <smartflow/types.h>

QT_BEGIN_NAMESPACE
class QWidget;
QT_END_NAMESPACE

namespace smartflow
{
struct WorkspaceState;

/// @brief Asks which file to open, import, export or save, and passes the answer to WorkspaceFiles. Nothing happens
/// when the person cancels, or when the host closes the workspace while a dialog is open.
class WorkspaceFileDialogs final
{
  public:
    WorkspaceFileDialogs(WorkspaceState& workspaceState, QWidget& workspaceWidget);

    void open(); // a project, workspace or graph
    void saveProject();
    void exportWorkspace();
    void exportDiagnostics();
    void importGraph();
    void exportGraph(); // asks for a workflow name first when the graph has none
    void importComponent();
    void exportComponent(Object component);

  private:
    WorkspaceState& workspaceState;
    QWidget& workspaceWidget;
};
} // namespace smartflow
