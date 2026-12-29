#include "runSession.h"
#include "../internal.h"
#include <exception>

namespace smartflow::detail
{
RunSession::RunSession(const std::vector<CompiledStep>& steps, const Registry& registry, const Object& context,
                       const std::atomic_bool& stop, RunnerReport& report, Cache* cache, ExecutionOptions options)
    : steps{steps}, registry{registry}, context{context}, stop{stop}, report{report}, results{cache, registry, context},
      scheduler{steps, report, options}, previews{steps, context, stop, report, scheduler}, keys(steps.size()),
      workers{steps.size(), scheduler.parallel(), stop, report,
              [this](const RunEvent& event)
              {
                  if (handle(event) && !event.terminal())
                      this->report.publish();
              }}
{
}

// Check settled outputs before reporting or caching them, then ready or skip consumers.
void RunSession::finish(int index, bool ok, QJsonValue value, QString reason, double at,
                        std::optional<Object> cachedPorts)
{
    const CompiledStep& step{steps[index]};
    previews.retire(step);
    const bool reused{cachedPorts.has_value()};
    Object ports{cachedPorts.value_or(Object{})};
    if (value.isUndefined())
        value = QJsonValue();
    if (ok && !reused && !stop)
        try
        {
            ports = settledOutputPorts(registry, step.registration.step->outputs, value);
        }
        catch (const std::exception& error)
        {
            ok = false;
            reason = QString::fromUtf8(error.what());
        }
    if (stop && !reused)
    {
        scheduler.release(index);
        report.cancel(step.id, at);
    }
    else if (ok)
    {
        report.settle(step, value, ports, reused, at);
        if (!reused)
            results.store(keys[index], value);
        scheduler.settle(index);
    }
    else
    {
        report.fail(step, reason, at);
        for (int consumer : scheduler.fail(index))
        {
            previews.retire(steps[consumer]);
            report.skip(steps[consumer].id);
        }
    }
}

// Applies one event from a running step. Returns whether the snapshot changed.
bool RunSession::handle(const RunEvent& event)
{
    const CompiledStep& step{steps[event.step]};
    if (event.terminal())
    {
        workers.join(event.step);
        finish(event.step, event.kind == RunEvent::Done, event.value, event.reason, event.progressOrTime);
        return true;
    }
    if (!scheduler.running(event.step) || stop)
        return false;
    if (event.kind == RunEvent::Preview)
    {
        previews.publish(step, event.value);
        return true;
    }
    return report.progress(step.id, event.progressOrTime);
}

Object RunSession::run()
{
    // Dispatch ready work within the scheduling policy and reuse matching settled results.
    report.publish();
    for (;;)
    {
        bool changed{false};
        while (!stop)
        {
            const int index{scheduler.nextReady()};
            if (index < 0)
                break;
            const CompiledStep& step{steps[index]};
            Object inputs;
            for (auto source{step.sources.constBegin()}; source != step.sources.constEnd(); ++source)
            {
                const PortEndpoint& endpoint{source.value()};
                inputs[source.key()] = report.settled(endpoint.node.value).toObject().value(endpoint.port);
            }
            const std::optional<CachedResult> cached{results.lookup(step, inputs, keys[index])};
            if (cached)
            {
                finish(index, true, cached->value, {}, report.elapsedMs(), cached->ports);
                if (scheduler.parallel())
                    changed = true;
                else
                    report.publish();
                continue;
            }
            if (stop)
                break;
            const int demand{scheduler.start(index)};
            workers.start(index, step, inputs, context, demand);
            if (scheduler.parallel())
                changed = true;
        }
        if (changed)
            report.publish();
        if (!scheduler.busy())
            break;
        changed = false;
        for (const RunEvent& event : workers.take())
        {
            // The state before a step ends is always published, so its last preview can be observed.
            if (changed && event.terminal())
            {
                report.publish();
                changed = false;
            }
            changed |= handle(event);
        }
        if (changed)
            report.publish();
    }
    const bool stalled{scheduler.cancelRemaining()};
    return report.finish(stalled, stop);
}
} // namespace smartflow::detail
