#include "runner.h"
#include "runnerReport.h"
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
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

namespace smartflow
{
using detail::partialPorts;

static QString nodeId(Object e)
{
    return e["node"].toString();
}

static QString port(Object e)
{
    return e["port"].toString();
}

// The port whose value a run lists under outputs: the single declaration, or the first port by name.
static QString primaryOutput(const Object& contract)
{
    auto single = contract["output"].toObject()["port"];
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

    Object node, inputs;
    QString id, primary;
    const Step* step = nullptr;
    const Implementation* impl = nullptr;
    QMap<QString, Object> sources; // input port -> producing endpoint
    QStringList producers;
    std::vector<int> consumers;
    int pending = 0, demand = 1;
    bool reentrant = false;
    QStringList exclusive;
    State state = Waiting;
    double fraction = 0;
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
    double number = 0; // a fraction for Progress, a finish time for Done and Failed
};
} // namespace

// A complete return value as {port:value}: the value itself for a contract's single output, an object
// keyed by port for its outputs. Throws when a declared port is missing.
static Object split(const Object& contract, const QJsonValue& value)
{
    auto declared = outputsOf(contract);
    if (!contract["outputs"].isObject())
        return declared.isEmpty() ? Object{} : Object{{declared.begin().key(), value}};
    Object ports;
    for (auto name : declared.keys())
    {
        if (!value.toObject().contains(name))
            throw std::runtime_error(("Missing output " + name + ".").toStdString());
        ports[name] = value.toObject().value(name);
    }
    return ports;
}

static Object effectiveParams(const Object& algorithm, const Object& node)
{
    auto params = defaults(algorithm);
    const auto saved = node["params"].toObject();
    for (auto key : saved.keys())
        params[key] = saved.value(key);
    return params;
}

// The calling thread coordinates the run: it alone changes reports, values and the cache and calls the
// observer. Sequential mode invokes each operation inline. Parallel mode starts one thread per running
// step; those threads only post events back.
Object execute(const Object& g, const Registry& reg, const Object& ctx, const std::atomic_bool& stop, Observer updates,
               Cache* cache, ExecutionOptions options)
{
    QElapsedTimer clock;
    clock.start();
    auto now = [&] { return clock.nsecsElapsed() / 1e6; };
    auto issues = validate(g, reg);
    Object reports, outputs, values;
    QString phase = issues.isEmpty() ? "running" : "failed";
    auto runId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    // The run schedules the steps of every instance next to the graph's own.
    const auto flat = issues.isEmpty() ? flattened(g) : Object{{"graph", g}};
    const auto steps = flat["graph"].toObject(), scopes = flat["scopes"].toObject();
    auto nodes = steps["nodes"].toArray();
    int completed = 0;
    const detail::ComponentReports componentReports(g, steps, scopes, reg);
    auto named = [&](const QString& step)
    {
        const auto scope = scopes[step].toObject();
        return scope.isEmpty() ? step : scope["instance"].toString() + " / " + scope["node"].toString();
    };
    auto snapshot = [&]
    {
        const auto entries = componentReports.snapshot(reports, outputs, values);
        return Object{{"id", runId},
                      {"graph", g},
                      {"phase", phase},
                      {"nodes", entries.nodes},
                      {"outputs", entries.outputs},
                      {"values", entries.values},
                      {"completed", completed},
                      {"total", nodes.size()},
                      {"elapsedMs", now()},
                      {"scopes", scopes},
                      {"diagnostics", Array::fromStringList(issues)}};
    };
    auto publish = [&]
    {
        if (updates)
            updates(snapshot());
    };
    if (!issues.isEmpty())
        return snapshot();
    const bool parallel = options.mode == ExecutionOptions::Parallel;
    const auto coordinator = std::this_thread::get_id();
    const int budget = qBound(1, options.maxThreads, 64);

    std::mutex mutex;
    std::condition_variable wake;
    std::deque<Event> queue;
    std::atomic_bool abandoned{false};
    std::vector<Slot> plan(nodes.size());

    // Declared after everything the step threads use, so they are joined before any of it goes away.
    struct Join
    {
        std::vector<Slot>& plan;
        std::atomic_bool& abandoned;

        ~Join()
        {
            abandoned = true;
            for (auto& s : plan)
                if (s.thread)
                    s.thread->wait();
        }
    } join{plan, abandoned};

    QHash<QString, int> index;
    for (int i = 0; i < nodes.size(); ++i)
    {
        auto& s = plan[i];
        s.node = nodes[i].toObject();
        s.id = s.node["id"].toString();
        s.step = reg.step(s.node["contract"].toObject());
        s.impl = reg.algorithm(s.step, s.node["algorithm"].toObject());
        s.primary = primaryOutput(s.step->descriptor);
        auto policy = s.impl->descriptor["execution"].toObject();
        s.reentrant = policy["reentrant"].toBool();
        s.demand = qBound(1, policy["threadLimit"].toInt(1), budget);
        for (auto name : policy["exclusive"].toArray())
            s.exclusive << name.toString();
        index[s.id] = i;
    }
    for (auto v : steps["edges"].toArray())
    {
        auto e = v.toObject(), from = e["from"].toObject(), to = e["to"].toObject();
        auto& s = plan[index[nodeId(to)]];
        s.sources[port(to)] = from;
        if (!s.producers.contains(nodeId(from)))
        {
            s.producers << nodeId(from);
            plan[index[nodeId(from)]].consumers.push_back(index[s.id]);
        }
    }
    auto report = [&](const Slot& s) { return reports.value(s.id).toObject(); };
    auto makeReady = [&](Slot& s)
    {
        s.state = Slot::Ready;
        auto r = report(s);
        r["status"] = "ready";
        r["readyMs"] = now();
        reports[s.id] = r;
    };
    for (auto& s : plan)
    {
        s.pending = s.producers.size();
        reports[s.id] = Object{{"status", "waiting"}};
        if (!s.pending)
            makeReady(s);
    }

    int running = 0, reserved = 0, guarded = 0;
    bool failed = false;
    QSet<QString> held;
    QHash<QString, Object> provisional, derived; // values published by running steps, and previews of later ones
    auto available = [&](const QString& id)
    {
        if (values.contains(id))
            return values.value(id).toObject();
        return provisional.contains(id) ? provisional.value(id) : derived.value(id);
    };
    // Whether the policy lets this step's code run now, next to the steps already running.
    auto allowed = [&](const Slot& s)
    {
        if (!s.reentrant && guarded)
            return false;
        for (auto name : s.exclusive)
            if (held.contains(name))
                return false;
        return true;
    };
    // Recompute lightweight downstream views from the latest available values.
    // Preview failures retract only the provisional view. Only terminal invocations populate the cache.
    auto previewDependents = [&](QString producer)
    {
        QStringList pending{producer};
        while (!pending.isEmpty() && !stop)
        {
            auto changed = pending.takeFirst();
            for (auto& s : plan)
            {
                if ((s.state != Slot::Waiting && s.state != Slot::Ready) || !s.producers.contains(changed) ||
                    !s.impl->preview || (parallel && !allowed(s)))
                    continue;
                Object inputs;
                for (auto i = s.sources.begin(); i != s.sources.end(); ++i)
                {
                    auto source = available(nodeId(i.value()));
                    if (source.contains(port(i.value())))
                        inputs[i.key()] = source.value(port(i.value()));
                }
                bool ready = true;
                for (auto k : s.step->descriptor.value("inputs").toObject().keys())
                    if (!s.step->descriptor.value("optional").toArray().contains(k) && !inputs.contains(k))
                        ready = false;
                auto r = report(s);
                QJsonValue view(QJsonValue::Undefined);
                if (ready)
                {
                    auto params = effectiveParams(s.impl->descriptor, s.node);
                    try
                    {
                        view = s.impl->preview({inputs, params, ctx, [&] { return stop.load(); }, [](QJsonValue) {}});
                    }
                    catch (...)
                    {
                    }
                }
                if (view.isUndefined())
                {
                    if (!r.contains("preview"))
                        continue;
                    r.remove("preview");
                    derived.remove(s.id);
                }
                else
                {
                    if (r.value("preview") == view && derived.contains(s.id))
                        continue;
                    r["preview"] = view;
                    derived[s.id] = partialPorts(s.step->descriptor, view);
                }
                reports[s.id] = r;
                if (!pending.contains(s.id))
                    pending.append(s.id);
            }
        }
    };
    auto release = [&](Slot& s)
    {
        if (s.state != Slot::Running)
            return;
        --running;
        reserved -= s.demand;
        guarded -= !s.reentrant;
        for (auto name : s.exclusive)
            held.remove(name);
    };
    // Ends a step with its return value or its failure, then readies or skips its consumers.
    auto finish = [&](Slot& s, bool ok, QJsonValue value, QString reason, QString status, double at)
    {
        release(s);
        provisional.remove(s.id);
        derived.remove(s.id);
        auto r = report(s);
        r.remove("preview");
        r["finishedMs"] = at;
        Object ports;
        if (value.isUndefined())
            value = QJsonValue();
        const bool cancelled = stop && status != "reused";
        if (ok && !cancelled)
            try
            {
                ports = split(s.step->descriptor, value);
            }
            catch (const std::exception& e)
            {
                ok = false;
                reason = QString::fromUtf8(e.what());
            }
        if (cancelled)
        {
            s.state = Slot::Cancelled;
            r["status"] = "cancelled";
        }
        else if (ok)
        {
            s.state = Slot::Settled;
            s.fraction = 1;
            r["status"] = status;
            r["fraction"] = 1;
            values[s.id] = ports;
            outputs[s.id] = s.primary.isEmpty() ? value : ports.value(s.primary);
            ++completed;
            if (cache && status != "reused")
            {
                if (cache->size() >= 256)
                    cache->erase(cache->begin());
                cache->insert(s.key, value);
            }
        }
        else
        {
            s.state = Slot::Failed;
            failed = true;
            r["status"] = "failed";
            r["reason"] = reason;
            issues << named(s.id) + ": " + reason;
        }
        reports[s.id] = r;
        // Previews computed from this step's provisional value no longer feed later previews.
        for (std::vector<int> stale = s.consumers; !stale.empty();)
        {
            auto& c = plan[stale.back()];
            stale.pop_back();
            if (derived.remove(c.id))
                stale.insert(stale.end(), c.consumers.begin(), c.consumers.end());
        }
        if (s.state == Slot::Settled)
            for (int c : s.consumers)
            {
                if (--plan[c].pending == 0 && plan[c].state == Slot::Waiting)
                    makeReady(plan[c]);
            }
        else if (s.state == Slot::Failed)
        {
            std::vector<int> pending = s.consumers;
            while (!pending.empty())
            {
                auto& c = plan[pending.back()];
                pending.pop_back();
                if (c.state != Slot::Waiting && c.state != Slot::Ready)
                    continue;
                c.state = Slot::Skipped;
                derived.remove(c.id);
                auto skipped = report(c);
                skipped.remove("preview");
                skipped["status"] = "skipped";
                skipped["reason"] = "Upstream step failed.";
                reports[c.id] = skipped;
                pending.insert(pending.end(), c.consumers.begin(), c.consumers.end());
            }
        }
    };
    // Applies one event from a running step. Returns whether the snapshot changed.
    auto handle = [&](const Event& event)
    {
        auto& s = plan[event.node];
        if (event.kind == Event::Done || event.kind == Event::Failed)
        {
            if (s.thread)
            {
                s.thread->wait();
                s.thread.reset();
            }
            finish(s, event.kind == Event::Done, event.value, event.reason, "complete", event.number);
            return true;
        }
        if (s.state != Slot::Running || stop)
            return false;
        auto r = report(s);
        if (event.kind == Event::Preview)
        {
            r["preview"] = event.value;
            reports[s.id] = r;
            provisional[s.id] = partialPorts(s.step->descriptor, event.value);
            previewDependents(s.id);
            return true;
        }
        // Progress only moves forward, in steps of at least one percent.
        double fraction = event.number >= 1 ? 1 : event.number; // a NaN fails every comparison below
        if (!(fraction >= s.fraction + .01) && !(fraction == 1 && s.fraction < 1))
            return false;
        s.fraction = fraction;
        r["fraction"] = fraction;
        reports[s.id] = r;
        return true;
    };
    auto fits = [&](const Slot& s)
    {
        if (!parallel)
            return running == 0;
        return reserved + s.demand <= budget && allowed(s);
    };

    publish();
    for (;;)
    {
        bool changed = false;
        for (int i = 0; i < int(plan.size()) && !stop; ++i)
        {
            auto& s = plan[i];
            if (s.state != Slot::Ready || !fits(s))
                continue;
            s.inputs = {};
            for (auto p = s.sources.begin(); p != s.sources.end(); ++p)
                s.inputs[p.key()] = values.value(nodeId(p.value())).toObject().value(port(p.value()));
            s.key = QCryptographicHash::hash(QJsonDocument(Array{s.node, s.inputs, ctx}).toJson(QJsonDocument::Compact),
                                             QCryptographicHash::Sha256);
            bool cached = cache && cache->contains(s.key);
            if (cached)
                try
                {
                    split(s.step->descriptor, cache->value(s.key));
                }
                catch (const std::exception&)
                {
                    cached = false; // stored under another declaration of the outputs
                    cache->remove(s.key);
                }
            if (cached)
            {
                finish(s, true, cache->value(s.key), {}, "reused", now());
                if (parallel)
                    changed = true;
                else
                    publish();
                i = -1; // a settled step may have readied an earlier one
                continue;
            }
            auto params = effectiveParams(s.impl->descriptor, s.node);
            s.state = Slot::Running;
            ++running;
            reserved += s.demand;
            guarded += !s.reentrant;
            for (auto name : s.exclusive)
                held.insert(name);
            auto r = report(s);
            r["status"] = "running";
            r["startedMs"] = now();
            r["fraction"] = 0;
            reports[s.id] = r;
            auto post = [&, i](Event::Kind kind, QJsonValue value, QString reason, double number)
            {
                Event event{i, kind, value, reason, number};
                if (!parallel && std::this_thread::get_id() == coordinator)
                {
                    bool terminal = kind == Event::Done || kind == Event::Failed;
                    if (terminal)
                    { // first, whatever the operation's own threads posted
                        std::deque<Event> earlier;
                        {
                            std::lock_guard<std::mutex> lock(mutex);
                            earlier.swap(queue);
                        }
                        for (auto& e : earlier)
                            if (handle(e))
                                publish();
                    }
                    if (handle(event) && !terminal)
                        publish();
                    return;
                }
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    queue.push_back(event);
                }
                wake.notify_one();
            };
            Invocation call{s.inputs,
                            params,
                            ctx,
                            [&] { return stop.load() || abandoned.load(); },
                            [post](QJsonValue partial) { post(Event::Preview, partial, {}, 0); },
                            [post](double fraction) { post(Event::Progress, {}, {}, fraction); },
                            s.demand};
            auto work = [call, post, invoke = s.impl->invoke, &clock]
            {
                try
                {
                    auto value = invoke(call);
                    post(Event::Done, value, {}, clock.nsecsElapsed() / 1e6);
                }
                catch (const std::exception& e)
                {
                    post(Event::Failed, {}, QString::fromUtf8(e.what()), clock.nsecsElapsed() / 1e6);
                }
                catch (...)
                {
                    post(Event::Failed, {}, "The operation failed with an unknown error.", clock.nsecsElapsed() / 1e6);
                }
            };
            if (parallel)
            {
                changed = true;
                s.thread.reset(QThread::create(work));
                s.thread->start();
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
            std::unique_lock<std::mutex> lock(mutex);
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
    bool stalled = false;
    for (auto& s : plan)
    {
        auto r = report(s);
        if (s.state == Slot::Waiting || s.state == Slot::Ready)
        {
            stalled = true;
            r["status"] = "cancelled";
        }
        r.remove("preview");
        reports[s.id] = r;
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
