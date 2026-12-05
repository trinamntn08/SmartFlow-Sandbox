#pragma once

namespace smartflow
{
struct WorkspaceState;

/// @brief Builds and refreshes the execution timeline.
class WorkspaceGantt
{
  public:
    explicit WorkspaceGantt(WorkspaceState& workspaceState);

    void buildGantt();
    void refreshGantt();

  private:
    WorkspaceState& workspaceState;
};
} // namespace smartflow
