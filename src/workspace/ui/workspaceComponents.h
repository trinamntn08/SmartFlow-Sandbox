#pragma once
#include <smartflow/types.h>

namespace smartflow
{
struct WorkspaceState;

/// @brief Builds component menus and dialogs.
class WorkspaceComponents
{
  public:
    explicit WorkspaceComponents(WorkspaceState& workspaceState);

    void buildComponents();
    void refreshComponents();

  private:
    void importComponent();
    void exportComponent(Object component);
    void openComponentDialog();

    WorkspaceState& workspaceState;
};
} // namespace smartflow
