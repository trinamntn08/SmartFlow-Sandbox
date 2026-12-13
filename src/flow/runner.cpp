#include "runner.h"
#include "resultCache.h"
#include "internal.h"
#include "runnerReport.h"
#include "component.h"
#include "stepRegistry.h"
#include "validation.h"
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
using detail::nodeId;
using detail::outputPorts;
using detail::port;
using detail::settledOutputPorts;

// The port whose value a run lists under outputs: the single declaration, or the first port by name.
static QString primaryOutput(const Object& contract)
{
    QJsonValue single{contract.value("output").toObject().value("port")};
    return single.isString() ? single.toString() : outputsOf(contract).keys().value(0);
}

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

    Object node;
    Object inputs;
    QString id;
    QString primary;
    const Step* step{nullptr};
    const Implementation* impl{nullptr};
    QMap<QString, Object> sources; // input port -> producing endpoint
    QStringList producers;
    std::vector<int> consumers;
    int pending{0};
    int demand{1};
    bool reentrant{false};
    QStringList exclusive;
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

static Object effectiveParams(const Object& algorithm, const Object& node)
{
    Object params{defaults(algorithm)};
    const auto saved{node["params"].toObject()};
    for (auto key : saved.keys())
        params[key] = saved.value(key);
    return params;
}

static QByteArray cacheKey(const Slot& slot, const Object& params, const Object& context)
{
    const Object& contract{slot.step->descriptor};
    const Object& algorithm{slot.impl->descriptor};
    const Array identity{slot.id,
                         contract.value("id"),
                         contract.value("version"),
                         algorithm.value("id"),
                         algorithm.value("version"),
                         params,
                         slot.inputs,
                         context,
                         contract.value("output"),
                         contract.value("outputs")};
    return QCryptographicHash::hash(QJsonDocument(identity).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256);
}

// The calling thread coordinates the run: it alone changes reports, values and the cache and calls the
// observer. Sequential mode invokes each operation inline. Parallel mode starts one thread per running
// step; those threads only post events back.
Object execute(const Object& graph, const Registry& registry, const Object& context, const std::atomic_bool& stop,
               Observer updates, Cache* cache, ExecutionOptions options)
{
    QElapsedTimer clock;
    clock.start();
    auto now{[&] { return clock.nsecsElapsed() / 1e6; }};
    QStringList issues{validate(graph, registry)};
    Object reports;
    Object outputs;
    Object settledValues;
    QString phase{issues.isEmpty() ? "running" : "failed"};
    auto runId{QUuid::createUuid().toString(QUuid::WithoutBraces)};
    // The run schedules the steps of every instance next to the graph's own.
    const Object flat{issues.isEmpty() ? flattened(graph) : Object{{"graph", graph}}};
    const auto steps{flat["graph"].toObject()};
    const auto scopes{flat["scopes"].toObject()};
    auto nodes{steps["nodes"].toArray()};
    int completed{0};
    const detail::ComponentReports componentReports(graph, steps, scopes, registry);
    auto named{[&](const QString& step)
               {
                   const auto scope{scopes[step].toObject()};
                   return scope.isEmpty() ? step : scope["instance"].toString() + " / " + scope["node"].toString();
               }};
    // Keep null entries for unsettled component producers in observed reports after the first snapshot.
    bool hasPublishedSnapshot{false};
    auto snapshot{[&]
                  {
                      const detail::ReportEntries entries{
                          componentReports.snapshot(reports, outputs, settledValues, hasPublishedSnapshot)};
                      return Object{{"id", runId},
                                    {"graph", graph},
                                    {"phase", phase},
                                    {"nodes", entries.nodes},
                                    {"outputs", entries.outputs},
                                    {"values", entries.values},
                                    {"completed", completed},
                                    {"total", nodes.size()},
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
    std::vector<Slot> plan{std::vector<Slot>(nodes.size())};

    // Declared after everything the step threads use, so they are joined before any of it goes away.
    struct Join
    {
        std::vector<Slot>& plan;
        std::atomic_bool& abandoned;

        ~Join()
        {
            abandoned = true;
            for (auto& slot : plan)
                if (slot.thread)
                    slot.thread->wait();
        }
    } join{plan, abandoned};

    // Build the scheduling plan and connect each consumer to its upstream producers.
    QHash<QString, int> index;
    for (int i{0}; i < nodes.size(); ++i)
    {
        Slot& slot{plan[i]};
        slot.node = nodes[i].toObject();
        slot.id = slot.node["id"].toString();
        slot.step = registry.step(slot.node["contract"].toObject());
        slot.impl = registry.algorithm(slot.step, slot.node["algorithm"].toObject());
        slot.primary = primaryOutput(slot.step->descriptor);
        auto policy{slot.impl->descriptor["execution"].toObject()};
        slot.reentrant = policy["reentrant"].toBool();
        slot.demand = qBound(1, policy["threadLimit"].toInt(1), budget);
        for (auto name : policy["exclusive"].toArray())
            slot.exclusive << name.toString();
        index[slot.id] = i;
    }
    for (auto edgeValue : steps["edges"].toArray())
    {
        auto edge{edgeValue.toObject()};
        auto from{edge["from"].toObject()};
        auto to{edge["to"].toObject()};
        Slot& slot{plan[index[nodeId(to)]]};
        slot.sources[port(to)] = from;
        if (!slot.producers.contains(nodeId(from)))
        {
            slot.producers << nodeId(from);
            plan[index[nodeId(from)]].consumers.push_back(index[slot.id]);
        }
    }
    auto report{[&](const Slot& slot) { return reports.value(slot.id).toObject(); }};
    auto makeReady{[&](Slot& slot)
                   {
                       slot.state = Slot::Ready;
                       Object nodeReport{report(slot)};
                       nodeReport["status"] = "ready";
                       nodeReport["readyMs"] = now();
                       reports[slot.id] = nodeReport;
                   }};
    for (auto& slot : plan)
    {
        slot.pending = slot.producers.size();
        reports[slot.id] = Object{{"status", "waiting"}};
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
                     if (!slot.reentrant && guarded)
                         return false;
                     for (auto name : slot.exclusive)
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
                for (auto& slot : plan)
                {
                    if ((slot.state != Slot::Waiting && slot.state != Slot::Ready) ||
                        !slot.producers.contains(changed) || !slot.impl->preview || (parallel && !allowed(slot)))
                        continue;
                    Object inputs;
                    for (auto i{slot.sources.begin()}; i != slot.sources.end(); ++i)
                    {
                        Object source{available(nodeId(i.value()))};
                        if (source.contains(port(i.value())))
                            inputs[i.key()] = source.value(port(i.value()));
                    }
                    bool ready{true};
                    for (auto inputName : slot.step->descriptor.value("inputs").toObject().keys())
                        if (!slot.step->descriptor.value("optional").toArray().contains(inputName) &&
                            !inputs.contains(inputName))
                            ready = false;
                    Object nodeReport{report(slot)};
                    QJsonValue view{QJsonValue::Undefined};
                    if (ready)
                    {
                        Object params{effectiveParams(slot.impl->descriptor, slot.node)};
                        try
                        {
                            view = slot.impl->preview(
                                {inputs, params, context, [&] { return stop.load(); }, [](QJsonValue) {}});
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
                        derived.remove(slot.id);
                    }
                    else
                    {
                        if (nodeReport.value("preview") == view && derived.contains(slot.id))
                            continue;
                        nodeReport["preview"] = view;
                        derived[slot.id] = outputPorts(slot.step->descriptor, view);
                    }
                    reports[slot.id] = nodeReport;
                    if (!pending.contains(slot.id))
                        pending.append(slot.id);
                }
            }
        }};
    auto release{[&](Slot& slot)
                 {
                     if (slot.state != Slot::Running)
                         return;
                     --running;
                     reserved -= slot.demand;
                     guarded -= !slot.reentrant;
                     for (auto name : slot.exclusive)
                         held.remove(name);
                 }};
    // Checks a step's settled outputs before reporting or caching them, then readies or skips its consumers.
    auto finish{[&](Slot& slot, bool ok, QJsonValue value, QString reason, double at,
                    std::optional<Object> cachedPorts = std::nullopt)
                {
                    release(slot);
                    provisional.remove(slot.id);
                    derived.remove(slot.id);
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
                            ports = settledOutputPorts(registry, slot.step->descriptor, value);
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
                        settledValues[slot.id] = ports;
                        outputs[slot.id] = slot.primary.isEmpty() ? value : ports.value(slot.primary);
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
                        issues << named(slot.id) + ": " + reason;
                    }
                    reports[slot.id] = nodeReport;
                    // Previews computed from this step's provisional value no longer feed later previews.
                    for (std::vector<int> stale{slot.consumers}; !stale.empty();)
                    {
                        Slot& consumer{plan[stale.back()]};
                        stale.pop_back();
                        if (derived.remove(consumer.id))
                            stale.insert(stale.end(), consumer.consumers.begin(), consumer.consumers.end());
                    }
                    if (slot.state == Slot::Settled)
                        for (int consumer : slot.consumers)
                        {
                            if (--plan[consumer].pending == 0 && plan[consumer].state == Slot::Waiting)
                                makeReady(plan[consumer]);
                        }
                    else if (slot.state == Slot::Failed)
                    {
                        std::vector<int> pending{slot.consumers};
                        while (!pending.empty())
                        {
                            Slot& consumer{plan[pending.back()]};
                            pending.pop_back();
                            if (consumer.state != Slot::Waiting && consumer.state != Slot::Ready)
                                continue;
                            consumer.state = Slot::Skipped;
                            derived.remove(consumer.id);
                            Object skipped{report(consumer)};
                            skipped.remove("preview");
                            skipped["status"] = "skipped";
                            skipped["reason"] = "Upstream step failed.";
                            reports[consumer.id] = skipped;
                            pending.insert(pending.end(), consumer.consumers.begin(), consumer.consumers.end());
                        }
                    }
                }};
    // Applies one event from a running step. Returns whether the snapshot changed.
    auto handle{[&](const Event& event)
                {
                    Slot& slot{plan[event.node]};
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
                        reports[slot.id] = nodeReport;
                        provisional[slot.id] = outputPorts(slot.step->descriptor, event.value);
                        previewDependents(slot.id);
                        return true;
                    }
                    // Progress only moves forward, in steps of at least one percent.
                    double fraction{event.number >= 1 ? 1 : event.number}; // a NaN fails every comparison below
                    if (!(fraction >= slot.fraction + .01) && !(fraction == 1 && slot.fraction < 1))
                        return false;
                    slot.fraction = fraction;
                    nodeReport["fraction"] = fraction;
                    reports[slot.id] = nodeReport;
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
        for (int i{0}; i < int(plan.size()) && !stop; ++i)
        {
            Slot& slot{plan[i]};
            if (slot.state != Slot::Ready || !fits(slot))
                continue;
            slot.inputs = {};
            for (auto source{slot.sources.begin()}; source != slot.sources.end(); ++source)
                slot.inputs[source.key()] =
                    settledValues.value(nodeId(source.value())).toObject().value(port(source.value()));
            const Object params{effectiveParams(slot.impl->descriptor, slot.node)};
            if (cache)
                slot.key = cacheKey(slot, params, context);
            QJsonValue cachedValue;
            std::optional<Object> cachedPorts;
            if (cache && cache->contains(slot.key))
                try
                {
                    cachedValue = cache->value(slot.key);
                    if (cachedValue.isUndefined())
                        cachedValue = QJsonValue();
                    cachedPorts = settledOutputPorts(registry, slot.step->descriptor, cachedValue);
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
            guarded += !slot.reentrant;
            for (auto name : slot.exclusive)
                held.insert(name);
            Object nodeReport{report(slot)};
            nodeReport["status"] = "running";
            nodeReport["startedMs"] = now();
            nodeReport["fraction"] = 0;
            reports[slot.id] = nodeReport;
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
                            params,
                            context,
                            [&] { return stop.load() || abandoned.load(); },
                            [post](QJsonValue partial) { post(Event::Preview, partial, {}, 0); },
                            [post](double fraction) { post(Event::Progress, {}, {}, fraction); },
                            slot.demand};
            auto work{[call, post, invoke = slot.impl->invoke, &clock]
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
    for (auto& slot : plan)
    {
        Object nodeReport{report(slot)};
        if (slot.state == Slot::Waiting || slot.state == Slot::Ready)
        {
            stalled = true;
            nodeReport["status"] = "cancelled";
        }
        nodeReport.remove("preview");
        reports[slot.id] = nodeReport;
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
