#include "runScheduler.h"

namespace smartflow::detail
{
RunScheduler::RunScheduler(const std::vector<CompiledStep>& steps, RunnerReport& report, ExecutionOptions options)
    : steps{steps}, report{report}, concurrent{options.mode == ExecutionOptions::Parallel},
      budget{qBound(1, options.maxThreads, runThreadLimit)}
{
    stepSlots.reserve(steps.size());
    for (int index{0}; index < int(steps.size()); ++index)
    {
        const CompiledStep& step{steps[index]};
        stepSlots.push_back({static_cast<int>(step.producers.size()),
                             qBound(1, step.registration.method->execution.threadLimit, budget)});
        if (stepSlots.back().pending)
            report.waiting(step.id);
        else
            report.ready(step.id);
    }
}

bool RunScheduler::parallel() const
{
    return concurrent;
}

bool RunScheduler::busy() const
{
    return dispatch.active > 0;
}

bool RunScheduler::running(int index) const
{
    return stepSlots[index].phase == RunSlot::Running;
}

bool RunScheduler::allowed(int index) const
{
    const Execution& policy{steps[index].registration.method->execution};
    if (!policy.reentrant && nonReentrantRunning)
        return false;
    for (const QString& name : policy.exclusive)
        if (heldResources.contains(name))
            return false;
    return true;
}

bool RunScheduler::awaiting(int index) const
{
    return stepSlots[index].phase == RunSlot::Waiting;
}

bool RunScheduler::canPreview(int index) const
{
    return !concurrent || allowed(index);
}

int RunScheduler::nextReady()
{
    return dispatch.next(stepSlots.data(), int(stepSlots.size()), nullptr,
                         [this](int index, int demand)
                         {
                             if (!concurrent)
                                 return !busy();
                             return demand <= budget && allowed(index);
                         });
}

int RunScheduler::start(int index)
{
    RunSlot& slot{stepSlots[index]};
    const CompiledStep& step{steps[index]};
    dispatch.start(slot);
    const Execution& policy{step.registration.method->execution};
    nonReentrantRunning += !policy.reentrant;
    for (const QString& name : policy.exclusive)
        heldResources.insert(name);
    report.running(step.id);
    return slot.demand;
}

void RunScheduler::release(int index)
{
    if (running(index))
    {
        const Execution& policy{steps[index].registration.method->execution};
        nonReentrantRunning -= !policy.reentrant;
        for (const QString& name : policy.exclusive)
            heldResources.remove(name);
    }
    dispatch.release(stepSlots[index]);
}

void RunScheduler::settle(int index)
{
    release(index);
    for (int consumer : steps[index].consumers)
        if (stepSlots[consumer].arrive())
            report.ready(steps[consumer].id);
}

std::vector<int> RunScheduler::fail(int index)
{
    release(index);
    std::vector<int> skipped;
    std::vector<int> pending{steps[index].consumers};
    while (!pending.empty())
    {
        const int consumer{pending.back()};
        pending.pop_back();
        if (!awaiting(consumer))
            continue;
        dispatch.release(stepSlots[consumer]);
        skipped.push_back(consumer);
        const std::vector<int>& downstream{steps[consumer].consumers};
        pending.insert(pending.end(), downstream.begin(), downstream.end());
    }
    return skipped;
}

bool RunScheduler::cancelRemaining()
{
    bool stalled{false};
    for (int index{0}; index < int(stepSlots.size()); ++index)
    {
        if (awaiting(index))
        {
            stalled = true;
            dispatch.release(stepSlots[index]);
            report.cancel(steps[index].id);
        }
    }
    return stalled;
}
} // namespace smartflow::detail
