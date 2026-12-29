#pragma once
#include "executionPlan.h"
#include "portableRun.h"
#include <QSet>

namespace smartflow::detail
{
/// @brief Tracks dependencies and shared resource reservations for one run in document order.
class RunScheduler
{
  public:
    RunScheduler(const std::vector<CompiledStep>& steps, RunnerReport& report, ExecutionOptions options);
    bool parallel() const;
    bool busy() const;
    bool running(int index) const;
    bool awaiting(int index) const;
    bool canPreview(int index) const;
    int nextReady();
    int start(int index);
    void settle(int index);
    std::vector<int> fail(int index);
    void release(int index);
    bool cancelRemaining();

  private:
    bool allowed(int index) const;
    const std::vector<CompiledStep>& steps;
    RunnerReport& report;
    const bool concurrent;
    const int budget;
    std::vector<RunSlot> stepSlots;
    RunDispatch dispatch;
    int nonReentrantRunning{0};
    QSet<QString> heldResources;
};
} // namespace smartflow::detail
