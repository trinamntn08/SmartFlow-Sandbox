#pragma once
#include <smartflow/runner.h>
#include <optional>

namespace smartflow
{
struct WorkspaceState;

/// @brief Schedules runs, handles cancellation, and reports progress.
class WorkspaceExecution
{
  public:
    explicit WorkspaceExecution(WorkspaceState& workspaceState);

    static ExecutionOptions boundedExecution(ExecutionOptions);
    QString validationMessage(const Object& graph);
    void setupLiveTimer();
    void stopRuns();
    void invalidate();
    void setExecution(ExecutionOptions);
    void setLive(bool);
    void scheduleLive();
    void begin(bool automatic = false); // an automatic run stays silent when the graph is invalid
    void cancelRun();

  private:
    void runLive();

    struct GraphValidation
    {
        Object graph;
        QString message;
    };

    WorkspaceState& workspaceState;
    std::optional<GraphValidation> validated;
};
} // namespace smartflow
