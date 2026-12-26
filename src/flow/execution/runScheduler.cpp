#include "runScheduler.h"

namespace smartflow::detail
{
RunScheduler::RunScheduler(const std::vector<CompiledStep>& steps, RunnerReport& report, ExecutionOptions options)
    : steps{steps}, report{report}, concurrent{options.mode == ExecutionOptions::Parallel},
      budget{qBound(1, options.maxThreads, 64)}
{
    states.reserve(steps.size());
    for (int index{0}; index < int(steps.size()); ++index)
    {
        const CompiledStep& step{steps[index]};
        states.push_back({static_cast<int>(step.producers.size()),
                          qBound(1, step.registration.method->execution.threadLimit, budget)});
        if (states.back().pending)
            report.waiting(step.id);
        else
            makeReady(index);
    }
}

bool RunScheduler::parallel() const
{
    return concurrent;
}

bool RunScheduler::busy() const
{
    return active > 0;
}

bool RunScheduler::running(int index) const
{
    return states[index].state == Running;
}

void RunScheduler::makeReady(int index)
{
    states[index].state = Ready;
    report.ready(steps[index].id);
}

bool RunScheduler::allowed(int index) const
{
    const Execution& policy{steps[index].registration.method->execution};
    if (!policy.reentrant && guarded)
        return false;
    for (const QString& name : policy.exclusive)
        if (held.contains(name))
            return false;
    return true;
}

bool RunScheduler::awaiting(int index) const
{
    const State state{states[index].state};
    return state == Waiting || state == Ready;
}

bool RunScheduler::canPreview(int index) const
{
    return !concurrent || allowed(index);
}

int RunScheduler::nextReady()
{
    while (cursor < int(states.size()))
    {
        const int index{cursor++};
        const Slot& slot{states[index]};
        if (slot.state != Ready)
            continue;
        if (!concurrent)
            return busy() ? -1 : index;
        if (reserved + slot.demand <= budget && allowed(index))
            return index;
    }
    return -1;
}

int RunScheduler::start(int index)
{
    Slot& slot{states[index]};
    const CompiledStep& step{steps[index]};
    slot.state = Running;
    ++active;
    reserved += slot.demand;
    const Execution& policy{step.registration.method->execution};
    guarded += !policy.reentrant;
    for (const QString& name : policy.exclusive)
        held.insert(name);
    report.running(step.id);
    return slot.demand;
}

void RunScheduler::release(int index)
{
    // Completion, including a cache hit, can make an earlier step runnable.
    cursor = 0;
    Slot& slot{states[index]};
    if (slot.state == Running)
    {
        const Execution& policy{steps[index].registration.method->execution};
        --active;
        reserved -= slot.demand;
        guarded -= !policy.reentrant;
        for (const QString& name : policy.exclusive)
            held.remove(name);
    }
    slot.state = Finished;
}

void RunScheduler::settle(int index)
{
    release(index);
    for (int consumer : steps[index].consumers)
    {
        Slot& slot{states[consumer]};
        if (slot.state == Waiting && --slot.pending == 0)
            makeReady(consumer);
    }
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
        Slot& slot{states[consumer]};
        if (slot.state != Waiting && slot.state != Ready)
            continue;
        slot.state = Finished;
        skipped.push_back(consumer);
        const std::vector<int>& downstream{steps[consumer].consumers};
        pending.insert(pending.end(), downstream.begin(), downstream.end());
    }
    return skipped;
}

bool RunScheduler::cancelRemaining()
{
    bool stalled{false};
    for (int index{0}; index < int(states.size()); ++index)
    {
        Slot& slot{states[index]};
        if (awaiting(index))
        {
            stalled = true;
            slot.state = Finished;
            report.cancel(steps[index].id);
        }
    }
    return stalled;
}
} // namespace smartflow::detail
