#pragma once
#include <smartflow/types.h>

namespace smartflow
{
struct WorkspaceState;
class WorkspaceUi;

/// @brief Builds component menus and dialogs.
class WorkspaceComponents
{
  public:
    WorkspaceComponents(WorkspaceState& workspaceState, WorkspaceUi& workspaceUi);

    void buildComponents();
    void refreshComponents();

  private:
    void importComponent();
    void exportComponent(Object component);
    void openComponentDialog();

    WorkspaceState& workspaceState;
    WorkspaceUi& workspaceUi;
    Object componentsShown; // the library and selection the menus were made for
};
} // namespace smartflow
