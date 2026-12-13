#include "runSession.h"
#include "internal.h"
#include <chrono>
#include <exception>

namespace smartflow::detail
{
RunSession::RunSession(const std::vector<CompiledStep>& steps, const Registry& registry, const Object& context,
                       const std::atomic_bool& stop, RunnerReport& report, Cache* cache, ExecutionOptions options)
    : registry{registry}, context{context}, stop{stop}, report{report}, results{cache, registry, context},
      parallel{options.mode == ExecutionOptions::Parallel}, budget{qBound(1, options.maxThreads, 64)},
      coordinator{std::this_thread::get_id()}
{
    states.reserve(steps.size());
    for (const CompiledStep& step : steps)
        states.emplace_back(step, budget);
}

RunSession::~RunSession()
{
    // Keep callbacks, queued events and step state alive until every worker has returned.
    abandoned = true;
    for (Slot& slot : states)
        if (slot.thread)
            slot.thread->wait();
}

void RunSession::makeReady(Slot& slot)
{
    slot.state = Slot::Ready;
    report.ready(slot.step.id);
}

bool RunSession::allowed(const Slot& slot) const
{
    if (!slot.step.policy.reentrant && guarded)
        return false;
    for (const QString& name : slot.step.policy.exclusive)
        if (held.contains(name))
            return false;
    return true;
}

bool RunSession::fits(const Slot& slot) const
{
    if (!parallel)
        return running == 0;
    return reserved + slot.demand <= budget && allowed(slot);
}

void RunSession::release(Slot& slot)
{
    if (slot.state != Slot::Running)
        return;
    --running;
    reserved -= slot.demand;
    guarded -= !slot.step.policy.reentrant;
    for (const QString& name : slot.step.policy.exclusive)
        held.remove(name);
}

Object RunSession::available(const QString& id) const
{
    const QJsonValue settled{report.settled(id)};
    if (!settled.isUndefined())
        return settled.toObject();
    return provisional.contains(id) ? provisional.value(id) : derived.value(id);
}

// Preview failures retract only the provisional view. Only terminal invocations populate the cache.
void RunSession::previewDependents(const QString& producer)
{
    QStringList pending{producer};
    while (!pending.isEmpty() && !stop)
    {
        QString changed{pending.takeFirst()};
        for (const Slot& slot : states)
        {
            if ((slot.state != Slot::Waiting && slot.state != Slot::Ready) || !slot.step.producers.contains(changed) ||
                !slot.step.registration.implementation->preview || (parallel && !allowed(slot)))
                continue;
            Object inputs;
            for (auto i{slot.step.sources.constBegin()}; i != slot.step.sources.constEnd(); ++i)
            {
                const PortEndpoint& endpoint{i.value()};
                const Object source{available(endpoint.node.value)};
                if (source.contains(endpoint.port))
                    inputs[i.key()] = source.value(endpoint.port);
            }
            bool ready{true};
            for (auto input{slot.step.ports.inputs.constBegin()}; input != slot.step.ports.inputs.constEnd(); ++input)
                if (!input.value().optional && !inputs.contains(input.key()))
                    ready = false;
            const QJsonValue previous{report.preview(slot.step.id)};
            QJsonValue view{QJsonValue::Undefined};
            if (ready)
            {
                try
                {
                    view = slot.step.registration.implementation->preview(
                        {inputs, slot.step.params, context, [this] { return stop.load(); }, [](QJsonValue) {}});
                }
                catch (...)
                {
                }
            }
            if (view.isUndefined())
            {
                if (previous.isUndefined())
                    continue;
                derived.remove(slot.step.id);
            }
            else
            {
                if (previous == view && derived.contains(slot.step.id))
                    continue;
                derived[slot.step.id] = outputPorts(slot.step.ports, view);
            }
            report.setPreview(slot.step.id, view);
            if (!pending.contains(slot.step.id))
                pending.append(slot.step.id);
        }
    }
}

// Check settled outputs before reporting or caching them, then ready or skip consumers.
void RunSession::finish(Slot& slot, bool ok, QJsonValue value, QString reason, double at,
                        std::optional<Object> cachedPorts)
{
    release(slot);
    provisional.remove(slot.step.id);
    derived.remove(slot.step.id);
    const bool reused{cachedPorts.has_value()};
    Object ports{cachedPorts.value_or(Object{})};
    if (value.isUndefined())
        value = QJsonValue();
    if (ok && !reused && !stop)
        try
        {
            ports = settledOutputPorts(registry, slot.step.ports, value);
        }
        catch (const std::exception& error)
        {
            ok = false;
            reason = QString::fromUtf8(error.what());
        }
    if (stop && !reused)
    {
        slot.state = Slot::Cancelled;
        report.cancel(slot.step.id, at);
    }
    else if (ok)
    {
        slot.state = Slot::Settled;
        report.settle(slot.step, value, ports, reused, at);
        if (!reused)
            results.store(slot.key, value);
    }
    else
    {
        slot.state = Slot::Failed;
        report.fail(slot.step, reason, at);
    }
    // Previews computed from this step's provisional value no longer feed later previews.
    for (std::vector<int> stale{slot.step.consumers}; !stale.empty();)
    {
        Slot& consumer{states[stale.back()]};
        stale.pop_back();
        if (derived.remove(consumer.step.id))
            stale.insert(stale.end(), consumer.step.consumers.begin(), consumer.step.consumers.end());
    }
    if (slot.state == Slot::Settled)
        for (int consumer : slot.step.consumers)
        {
            if (--states[consumer].pending == 0 && states[consumer].state == Slot::Waiting)
                makeReady(states[consumer]);
        }
    else if (slot.state == Slot::Failed)
    {
        std::vector<int> pending{slot.step.consumers};
        while (!pending.empty())
        {
            Slot& consumer{states[pending.back()]};
            pending.pop_back();
            if (consumer.state != Slot::Waiting && consumer.state != Slot::Ready)
                continue;
            consumer.state = Slot::Skipped;
            derived.remove(consumer.step.id);
            report.skip(consumer.step.id);
            pending.insert(pending.end(), consumer.step.consumers.begin(), consumer.step.consumers.end());
        }
    }
}

// Applies one event from a running step. Returns whether the snapshot changed.
bool RunSession::handle(const Event& event)
{
    Slot& slot{states[event.node]};
    if (event.kind == Event::Done || event.kind == Event::Failed)
    {
        if (slot.thread)
        {
            slot.thread->wait();
            slot.thread.reset();
        }
        finish(slot, event.kind == Event::Done, event.value, event.reason, event.number);
        return true;
    }
    if (slot.state != Slot::Running || stop)
        return false;
    if (event.kind == Event::Preview)
    {
        report.setPreview(slot.step.id, event.value);
        provisional[slot.step.id] = outputPorts(slot.step.ports, event.value);
        previewDependents(slot.step.id);
        return true;
    }
    return report.progress(slot.step.id, event.number);
}

void RunSession::post(const Event& event)
{
    if (!parallel && std::this_thread::get_id() == coordinator)
    {
        const bool terminal{event.kind == Event::Done || event.kind == Event::Failed};
        if (terminal)
        {
            // Deliver anything posted by the operation's own threads before its terminal event.
            std::deque<Event> earlier;
            {
                std::lock_guard<std::mutex> lock{mutex};
                earlier.swap(queue);
            }
            for (const Event& previous : earlier)
                if (handle(previous))
                    report.publish();
        }
        if (handle(event) && !terminal)
            report.publish();
        return;
    }
    {
        std::lock_guard<std::mutex> lock{mutex};
        queue.push_back(event);
    }
    wake.notify_one();
}

void RunSession::start(int index, const Object& inputs)
{
    Slot& slot{states[index]};
    slot.state = Slot::Running;
    ++running;
    reserved += slot.demand;
    guarded += !slot.step.policy.reentrant;
    for (const QString& name : slot.step.policy.exclusive)
        held.insert(name);
    report.running(slot.step.id);
    Invocation call{inputs,
                    slot.step.params,
                    context,
                    [this] { return stop.load() || abandoned.load(); },
                    [this, index](QJsonValue partial) {
                        post({index, Event::Preview, partial, {}, 0});
                    },
                    [this, index](double fraction) {
                        post({index, Event::Progress, {}, {}, fraction});
                    },
                    slot.demand};
    auto work{
        [this, index, call, invoke = slot.step.registration.implementation->invoke]
        {
            try
            {
                QJsonValue value{invoke(call)};
                post({index, Event::Done, value, {}, report.elapsedMs()});
            }
            catch (const std::exception& error)
            {
                post({index, Event::Failed, {}, QString::fromUtf8(error.what()), report.elapsedMs()});
            }
            catch (...)
            {
                post({index, Event::Failed, {}, "The operation failed with an unknown error.", report.elapsedMs()});
            }
        }};
    if (parallel)
    {
        slot.thread.reset(QThread::create(work));
        slot.thread->start();
        return;
    }
    report.publish();
    work();
    report.publish();
}

Object RunSession::run()
{
    for (Slot& slot : states)
    {
        if (slot.pending)
            report.waiting(slot.step.id);
        else
            makeReady(slot);
    }

    // Dispatch ready work within the scheduling policy and reuse matching settled results.
    report.publish();
    for (;;)
    {
        bool changed{false};
        for (int i{0}; i < int(states.size()) && !stop; ++i)
        {
            Slot& slot{states[i]};
            if (slot.state != Slot::Ready || !fits(slot))
                continue;
            Object inputs;
            for (auto source{slot.step.sources.constBegin()}; source != slot.step.sources.constEnd(); ++source)
            {
                const PortEndpoint& endpoint{source.value()};
                inputs[source.key()] = report.settled(endpoint.node.value).toObject().value(endpoint.port);
            }
            const std::optional<CachedResult> cached{results.lookup(slot.step, inputs, slot.key)};
            if (cached)
            {
                finish(slot, true, cached->value, {}, report.elapsedMs(), cached->ports);
                if (parallel)
                    changed = true;
                else
                    report.publish();
                i = -1; // a settled step may have readied an earlier one
                continue;
            }
            if (stop)
                break;
            start(i, inputs);
            if (parallel)
                changed = true;
            else
                i = -1;
        }
        if (changed)
            report.publish();
        if (!running)
            break;
        std::deque<Event> batch;
        {
            std::unique_lock<std::mutex> lock{mutex};
            wake.wait_for(lock, std::chrono::milliseconds(25), [this] { return !queue.empty(); });
            batch.swap(queue);
        }
        changed = false;
        for (const Event& event : batch)
        {
            // The state before a step ends is always published, so its last preview can be observed.
            if (changed && (event.kind == Event::Done || event.kind == Event::Failed))
            {
                report.publish();
                changed = false;
            }
            changed |= handle(event);
        }
        if (changed)
            report.publish();
    }
    bool stalled{false};
    for (const Slot& slot : states)
    {
        if (slot.state == Slot::Waiting || slot.state == Slot::Ready)
        {
            stalled = true;
            report.cancel(slot.step.id);
        }
    }
    return report.finish(stalled, stop);
}
} // namespace smartflow::detail
