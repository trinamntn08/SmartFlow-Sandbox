#pragma once

namespace smartflow
{
struct WorkspaceState;
class WorkspaceUi;

/// @brief Builds and refreshes the execution timeline.
class WorkspaceGantt
{
  public:
    WorkspaceGantt(WorkspaceState& workspaceState, WorkspaceUi& workspaceUi);

    void buildGantt();
    void refreshGantt();
    void refreshSelection();
    void refreshLayout();

  private:
    WorkspaceState& workspaceState;
    WorkspaceUi& workspaceUi;
    double timelineZoom{1};
};
} // namespace smartflow
