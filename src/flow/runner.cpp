#include "runner.h"
#include "executionPlan.h"
#include "resultCache.h"
#include "internal.h"
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonDocument>
#include <QSet>
#include <QThread>
#include <QUuid>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <vector>

namespace smartflow
{
using detail::outputPorts;
using detail::settledOutputPorts;

namespace
{
struct Slot
{
    enum State
    {
        Waiting,
        Ready,
        Running,
        Settled,
        Failed,
        Skipped,
        Cancelled
    };

    Slot(const detail::CompiledStep& description, int budget)
        : step{description}, pending{static_cast<int>(step.producers.size())}, demand{step.policy.threads(budget)}
    {
    }

    const detail::CompiledStep& step;
    Object inputs;
    int pending;
    int demand;
    State state{Waiting};
    double fraction{0};
    QByteArray key;
    std::unique_ptr<QThread> thread;
};

struct Event
{
    enum Kind
    {
        Preview,
        Progress,
        Done,
        Failed
    };

    int node;
    Kind kind;
    QJsonValue value;
    QString reason;
    double number{0}; // a fraction for Progress, a finish time for Done and Failed
};
} // namespace

static QByteArray cacheKey(const Slot& slot, const Object& context)
{
    // Keep the registered JSON declarations in the cache identity.
    const Object& contract{slot.step.registration.step->descriptor};
    const Object& algorithm{slot.step.registration.implementation->descriptor};
    const Array identity{slot.step.id,
                         contract.value("id"),
                         contract.value("version"),
                         algorithm.value("id"),
                         algorithm.value("version"),
                         slot.step.params,
                         slot.inputs,
                         context,
                         contract.value("output"),
                         contract.value("outputs")};
    return QCryptographicHash::hash(QJsonDocument(identity).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256);
}

Object execute(const Object& graph, const Registry& registry, const Object& context, const std::atomic_bool& stop,
               Observer updates, Cache* cache, ExecutionOptions options)
{
    // One-shot reports include compilation time, as before.
    QElapsedTimer clock;
    clock.start();
    const ExecutionPlan plan{graph, registry};
    return plan.data->run(clock, context, stop, updates, cache, options);
}

Object ExecutionPlan::run(const Object& context, const std::atomic_bool& stop, Observer updates, Cache* cache,
                          ExecutionOptions options) const
{
    QElapsedTimer clock;
    clock.start();
    const std::shared_ptr<const Data> snapshot{data};
    return snapshot->run(clock, context, stop, updates, cache, options);
}

// The calling thread coordinates the run: it alone changes reports, values and the cache and calls the
// observer. Sequential mode invokes each operation inline. Parallel mode starts one thread per running
// step; those threads only post events back.
Object ExecutionPlan::Data::run(const QElapsedTimer& clock, const Object& context, const std::atomic_bool& stop,
                                const Observer& updates, Cache* cache, ExecutionOptions options) const
{
    auto now{[&] { return clock.nsecsElapsed() / 1e6; }};
    QStringList issues{diagnostics};
    Object reports;
    Object outputs;
    Object settledValues;
    QString phase{issues.isEmpty() ? "running" : "failed"};
    auto runId{QUuid::createUuid().toString(QUuid::WithoutBraces)};
    const qsizetype total{issues.isEmpty() ? static_cast<qsizetype>(steps.size()) : graph["nodes"].toArray().size()};
    int completed{0};
    // Keep null entries for unsettled component producers in observed reports after the first snapshot.
    bool hasPublishedSnapshot{false};
    auto snapshot{[&]
                  {
                      const detail::ReportEntries entries{componentReports.snapshot(
                          reports, outputs, settledValues, componentProducerPorts, hasPublishedSnapshot)};
                      return Object{{"id", runId},
                                    {"graph", graph},
                                    {"phase", phase},
                                    {"nodes", entries.nodes},
                                    {"outputs", entries.outputs},
                                    {"values", entries.values},
                                    {"completed", completed},
                                    {"total", total},
                                    {"elapsedMs", now()},
                                    {"scopes", scopes},
                                    {"diagnostics", Array::fromStringList(issues)}};
                  }};
    auto publish{[&]
                 {
                     if (updates)
                     {
                         updates(snapshot());
                         hasPublishedSnapshot = true;
                     }
                 }};
    if (!issues.isEmpty())
        return snapshot();
    if (cache)
        detail::trimResultCache(*cache);
    const bool parallel{options.mode == ExecutionOptions::Parallel};
    const std::thread::id coordinator{std::this_thread::get_id()};
    const int budget{qBound(1, options.maxThreads, 64)};

    std::mutex mutex;
    std::condition_variable wake;
    std::deque<Event> queue;
    std::atomic_bool abandoned{false};
    std::vector<Slot> states;
    states.reserve(steps.size());
    for (const detail::CompiledStep& step : steps)
        states.emplace_back(step, budget);

    // Declared after everything the step threads use, so they are joined before any of it goes away.
    struct Join
    {
        std::vector<Slot>& states;
        std::atomic_bool& abandoned;

        ~Join()
        {
            abandoned = true;
            for (auto& slot : states)
                if (slot.thread)
                    slot.thread->wait();
        }
    } join{states, abandoned};

    auto report{[&](const Slot& slot) { return reports.value(slot.step.id).toObject(); }};
    auto makeReady{[&](Slot& slot)
                   {
                       slot.state = Slot::Ready;
                       Object nodeReport{report(slot)};
                       nodeReport["status"] = "ready";
                       nodeReport["readyMs"] = now();
                       reports[slot.step.id] = nodeReport;
                   }};
    for (auto& slot : states)
    {
        reports[slot.step.id] = Object{{"status", "waiting"}};
        if (!slot.pending)
            makeReady(slot);
    }

    int running{0};
    int reserved{0};
    int guarded{0};
    bool failed{false};
    QSet<QString> held;
    QHash<QString, Object> provisional; // values published by running steps
    QHash<QString, Object> derived;     // previews of later steps
    auto available{[&](const QString& id)
                   {
                       if (settledValues.contains(id))
                           return settledValues.value(id).toObject();
                       return provisional.contains(id) ? provisional.value(id) : derived.value(id);
                   }};
    // Whether the policy lets this step's code run now, next to the steps already running.
    auto allowed{[&](const Slot& slot)
                 {
                     if (!slot.step.policy.reentrant && guarded)
                         return false;
                     for (const QString& name : slot.step.policy.exclusive)
                         if (held.contains(name))
                             return false;
                     return true;
                 }};
    // Recompute lightweight downstream views from the latest available values.
    // Preview failures retract only the provisional view. Only terminal invocations populate the cache.
    auto previewDependents{
        [&](QString producer)
        {
            QStringList pending{producer};
            while (!pending.isEmpty() && !stop)
            {
                QString changed{pending.takeFirst()};
                for (auto& slot : states)
                {
                    if ((slot.state != Slot::Waiting && slot.state != Slot::Ready) ||
                        !slot.step.producers.contains(changed) || !slot.step.registration.implementation->preview ||
                        (parallel && !allowed(slot)))
                        continue;
                    Object inputs;
                    for (auto i{slot.step.sources.constBegin()}; i != slot.step.sources.constEnd(); ++i)
                    {
                        const detail::PortEndpoint& endpoint{i.value()};
                        const Object source{available(endpoint.node.value)};
                        if (source.contains(endpoint.port))
                            inputs[i.key()] = source.value(endpoint.port);
                    }
                    bool ready{true};
                    for (auto input{slot.step.ports.inputs.constBegin()}; input != slot.step.ports.inputs.constEnd();
                         ++input)
                        if (!input.value().optional && !inputs.contains(input.key()))
                            ready = false;
                    Object nodeReport{report(slot)};
                    QJsonValue view{QJsonValue::Undefined};
                    if (ready)
                    {
                        try
                        {
                            view = slot.step.registration.implementation->preview(
                                {inputs, slot.step.params, context, [&] { return stop.load(); }, [](QJsonValue) {}});
                        }
                        catch (...)
                        {
                        }
                    }
                    if (view.isUndefined())
                    {
                        if (!nodeReport.contains("preview"))
                            continue;
                        nodeReport.remove("preview");
                        derived.remove(slot.step.id);
                    }
                    else
                    {
                        if (nodeReport.value("preview") == view && derived.contains(slot.step.id))
                            continue;
                        nodeReport["preview"] = view;
                        derived[slot.step.id] = outputPorts(slot.step.ports, view);
                    }
                    reports[slot.step.id] = nodeReport;
                    if (!pending.contains(slot.step.id))
                        pending.append(slot.step.id);
                }
            }
        }};
    auto release{[&](Slot& slot)
                 {
                     if (slot.state != Slot::Running)
                         return;
                     --running;
                     reserved -= slot.demand;
                     guarded -= !slot.step.policy.reentrant;
                     for (const QString& name : slot.step.policy.exclusive)
                         held.remove(name);
                 }};
    // Checks a step's settled outputs before reporting or caching them, then readies or skips its consumers.
    auto finish{[&](Slot& slot, bool ok, QJsonValue value, QString reason, double at,
                    std::optional<Object> cachedPorts = std::nullopt)
                {
                    release(slot);
                    provisional.remove(slot.step.id);
                    derived.remove(slot.step.id);
                    Object nodeReport{report(slot)};
                    nodeReport.remove("preview");
                    nodeReport["finishedMs"] = at;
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
                        nodeReport["status"] = "cancelled";
                    }
                    else if (ok)
                    {
                        slot.state = Slot::Settled;
                        slot.fraction = 1;
                        nodeReport["status"] = reused ? "reused" : "complete";
                        nodeReport["fraction"] = 1;
                        settledValues[slot.step.id] = ports;
                        const QString& primary{slot.step.ports.primaryOutput};
                        outputs[slot.step.id] = primary.isEmpty() ? value : ports.value(primary);
                        ++completed;
                        if (cache && !reused)
                            detail::storeResult(*cache, slot.key, value);
                    }
                    else
                    {
                        slot.state = Slot::Failed;
                        failed = true;
                        nodeReport["status"] = "failed";
                        nodeReport["reason"] = reason;
                        issues << slot.step.name + ": " + reason;
                    }
                    reports[slot.step.id] = nodeReport;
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
                            Object skipped{report(consumer)};
                            skipped.remove("preview");
                            skipped["status"] = "skipped";
                            skipped["reason"] = "Upstream step failed.";
                            reports[consumer.step.id] = skipped;
                            pending.insert(pending.end(), consumer.step.consumers.begin(),
                                           consumer.step.consumers.end());
                        }
                    }
                }};
    // Applies one event from a running step. Returns whether the snapshot changed.
    auto handle{[&](const Event& event)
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
                    Object nodeReport{report(slot)};
                    if (event.kind == Event::Preview)
                    {
                        nodeReport["preview"] = event.value;
                        reports[slot.step.id] = nodeReport;
                        provisional[slot.step.id] = outputPorts(slot.step.ports, event.value);
                        previewDependents(slot.step.id);
                        return true;
                    }
                    // Progress only moves forward, in steps of at least one percent.
                    double fraction{event.number >= 1 ? 1 : event.number}; // a NaN fails every comparison below
                    if (!(fraction >= slot.fraction + .01) && !(fraction == 1 && slot.fraction < 1))
                        return false;
                    slot.fraction = fraction;
                    nodeReport["fraction"] = fraction;
                    reports[slot.step.id] = nodeReport;
                    return true;
                }};
    auto fits{[&](const Slot& slot)
              {
                  if (!parallel)
                      return running == 0;
                  return reserved + slot.demand <= budget && allowed(slot);
              }};

    // Dispatch ready work within the scheduling policy and reuse matching settled results.
    publish();
    for (;;)
    {
        bool changed{false};
        for (int i{0}; i < int(states.size()) && !stop; ++i)
        {
            Slot& slot{states[i]};
            if (slot.state != Slot::Ready || !fits(slot))
                continue;
            slot.inputs = {};
            for (auto source{slot.step.sources.constBegin()}; source != slot.step.sources.constEnd(); ++source)
            {
                const detail::PortEndpoint& endpoint{source.value()};
                slot.inputs[source.key()] = settledValues.value(endpoint.node.value).toObject().value(endpoint.port);
            }
            if (cache)
                slot.key = cacheKey(slot, context);
            QJsonValue cachedValue;
            std::optional<Object> cachedPorts;
            if (cache && cache->contains(slot.key))
                try
                {
                    cachedValue = cache->value(slot.key);
                    if (cachedValue.isUndefined())
                        cachedValue = QJsonValue();
                    cachedPorts = settledOutputPorts(registry, slot.step.ports, cachedValue);
                }
                catch (const std::exception&)
                {
                    // Discard entries that fail the current output contract and invoke the step.
                    cache->remove(slot.key);
                }
            if (cachedPorts)
            {
                finish(slot, true, cachedValue, {}, now(), cachedPorts);
                if (parallel)
                    changed = true;
                else
                    publish();
                i = -1; // a settled step may have readied an earlier one
                continue;
            }
            if (stop)
                break;
            slot.state = Slot::Running;
            ++running;
            reserved += slot.demand;
            guarded += !slot.step.policy.reentrant;
            for (const QString& name : slot.step.policy.exclusive)
                held.insert(name);
            Object nodeReport{report(slot)};
            nodeReport["status"] = "running";
            nodeReport["startedMs"] = now();
            nodeReport["fraction"] = 0;
            reports[slot.step.id] = nodeReport;
            auto post{[&, i](Event::Kind kind, QJsonValue value, QString reason, double number)
                      {
                          Event event{i, kind, value, reason, number};
                          if (!parallel && std::this_thread::get_id() == coordinator)
                          {
                              bool terminal{kind == Event::Done || kind == Event::Failed};
                              if (terminal)
                              { // first, whatever the operation's own threads posted
                                  std::deque<Event> earlier;
                                  {
                                      std::lock_guard<std::mutex> lock{mutex};
                                      earlier.swap(queue);
                                  }
                                  for (auto& earlierEvent : earlier)
                                      if (handle(earlierEvent))
                                          publish();
                              }
                              if (handle(event) && !terminal)
                                  publish();
                              return;
                          }
                          {
                              std::lock_guard<std::mutex> lock{mutex};
                              queue.push_back(event);
                          }
                          wake.notify_one();
                      }};
            Invocation call{slot.inputs,
                            slot.step.params,
                            context,
                            [&] { return stop.load() || abandoned.load(); },
                            [post](QJsonValue partial) { post(Event::Preview, partial, {}, 0); },
                            [post](double fraction) { post(Event::Progress, {}, {}, fraction); },
                            slot.demand};
            auto work{[call, post, invoke = slot.step.registration.implementation->invoke, &clock]
                      {
                          try
                          {
                              QJsonValue value{invoke(call)};
                              post(Event::Done, value, {}, clock.nsecsElapsed() / 1e6);
                          }
                          catch (const std::exception& error)
                          {
                              post(Event::Failed, {}, QString::fromUtf8(error.what()), clock.nsecsElapsed() / 1e6);
                          }
                          catch (...)
                          {
                              post(Event::Failed, {}, "The operation failed with an unknown error.",
                                   clock.nsecsElapsed() / 1e6);
                          }
                      }};
            if (parallel)
            {
                changed = true;
                slot.thread.reset(QThread::create(work));
                slot.thread->start();
                continue;
            }
            publish();
            work();
            publish();
            i = -1;
        }
        if (changed)
            publish();
        if (!running)
            break;
        std::deque<Event> batch;
        {
            std::unique_lock<std::mutex> lock{mutex};
            wake.wait_for(lock, std::chrono::milliseconds(25), [&] { return !queue.empty(); });
            batch.swap(queue);
        }
        changed = false;
        for (auto& event : batch)
        {
            // The state before a step ends is always published, so its last preview can be observed.
            if (changed && (event.kind == Event::Done || event.kind == Event::Failed))
            {
                publish();
                changed = false;
            }
            changed |= handle(event);
        }
        if (changed)
            publish();
    }
    bool stalled{false};
    for (auto& slot : states)
    {
        Object nodeReport{report(slot)};
        if (slot.state == Slot::Waiting || slot.state == Slot::Ready)
        {
            stalled = true;
            nodeReport["status"] = "cancelled";
        }
        nodeReport.remove("preview");
        reports[slot.step.id] = nodeReport;
    }
    if (stalled && !stop)
    {
        issues << "No runnable node.";
        failed = true;
    }
    phase = stop ? "cancelled" : failed ? "failed" : "complete";
    return snapshot();
}
} // namespace smartflow
