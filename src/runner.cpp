#include "internal.h"
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QSet>
#include <QThread>
#include <QUuid>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>
namespace smartflow {
static QString nodeId(Object e) { return e["node"].toString(); }
static QString port(Object e) { return e["port"].toString(); }
static QString label(Object r) { return r["id"].toString() + "@" + QString::number(r["version"].toInt()); }
Object outputsOf(const Object& contract) {
    auto ports = contract["outputs"].toObject(), single = contract["output"].toObject();
    if (single["port"].isString())
        ports[single["port"].toString()] = single["schema"];
    return ports;
}
// The port whose value a run lists under outputs: the single declaration, or the first port by name.
static QString primaryOutput(const Object& contract) {
    auto single = contract["output"].toObject()["port"];
    return single.isString() ? single.toString() : outputsOf(contract).keys().value(0);
}
QString wireIssue(const Object& graph, const Registry& reg, Object from, Object to) {
    const auto src = contractOf(reg, findNode(graph, nodeId(from)));
    const auto dst = contractOf(reg, findNode(graph, nodeId(to)));
    auto output = outputsOf(src).value(port(from));
    auto input = dst["inputs"].toObject().value(port(to));
    if (!input.isString() || output != input)
        return QString("%1.%2 is incompatible with %3.%4. Choose matching port types.")
            .arg(nodeId(from), port(from), nodeId(to), port(to));
    QStringList pending{nodeId(to)};
    QSet<QString> seen;
    while (!pending.isEmpty()) {
        auto id = pending.takeLast();
        if (id == nodeId(from))
            return "This connection would form a cycle through " + id + ".";
        if (seen.contains(id))
            continue;
        seen.insert(id);
        for (auto v : graph["edges"].toArray()) {
            auto e = v.toObject();
            if (nodeId(e["from"].toObject()) == id)
                pending.append(nodeId(e["to"].toObject()));
        }
    }
    return {};
}
// The issues of one level: the graph itself, or the body of a component, whose exposed inputs are open.
static QStringList levelIssues(const Object& g, const Registry& reg, const QSet<QString>& open,
                               const QString& scope) {
    QStringList errors;
    QSet<QString> ids, connected;
    for (auto v : g["edges"].toArray()) {
        auto e = v.toObject(), to = e["to"].toObject();
        QString dest = nodeId(to) + "/" + port(to);
        if (connected.contains(dest))
            errors << "Multiple connections into " + scope + dest;
        connected.insert(dest);
        auto error = wireIssue(g, reg, e["from"].toObject(), to);
        if (!error.isEmpty())
            errors << scope + error;
    }
    for (auto v : g["nodes"].toArray()) {
        const auto n = v.toObject(), contract = n["contract"].toObject(), alg = n["algorithm"].toObject();
        auto id = n["id"].toString();
        if (ids.contains(id))
            errors << "Duplicate node ID " + scope + id;
        ids.insert(id);
        if (isInstance(n)) {
            const auto component = n["component"].toObject();
            auto issue = componentIssue(component);
            if (!issue.isEmpty()) {
                errors.prepend(scope + id + ": " + issue);
                continue;
            }
            if (contract["version"] != 1) {
                errors.prepend(scope + id + ": missing contract " + label(contract));
                continue;
            }
            if (alg["id"] != component["id"] || alg["version"] != component["version"]) {
                errors.prepend(scope + id + ": component algorithm does not match its embedded definition.");
                continue;
            }
            for (QString section : {"inputs", "outputs", "controls"})
                for (auto v : component[section].toArray()) {
                    const auto e = v.toObject();
                    const auto inner = findNode(component["graph"].toObject(), e["node"].toString());
                    const auto descriptor = section == "controls" ? algorithmOf(reg, inner) : contractOf(reg, inner);
                    if (descriptor.isEmpty())
                        continue; // the body check reports the missing registration
                    const auto fields = section == "controls" ? descriptor["parameters"].toObject()
                                        : section == "inputs" ? descriptor["inputs"].toObject()
                                                              : outputsOf(descriptor);
                    const auto member = section == "controls" ? "param" : "port";
                    if (!fields.contains(e[member].toString()))
                        errors << scope + id + ": component " + section + " " + e["id"].toString() +
                                      " refers to missing " + e["node"].toString() + "." + e[member].toString() + ".";
                }
        } else {
            auto* s = reg.step(contract);
            auto* a = reg.algorithm(s, alg);
            if (!s) {
                errors.prepend(scope + id + ": missing contract " + label(contract));
                continue;
            }
            if (!a || !a->invoke) {
                errors.prepend(scope + id + ": missing algorithm " + label(alg));
                continue;
            }
        }
        const auto descriptor = contractOf(reg, n);
        for (auto name : descriptor["inputs"].toObject().keys())
            if (!connected.contains(id + "/" + name) && !open.contains(id + "/" + name) &&
                !descriptor["optional"].toArray().contains(name))
                errors << scope + id + ": connect input " + name + ".";
        const auto fields = algorithmOf(reg, n)["parameters"].toObject(), params = n["params"].toObject();
        for (auto name : fields.keys()) {
            auto f = fields[name].toObject();
            auto d = f["default"];
            QJsonValue value = params.contains(name) ? params.value(name) : QJsonValue(d);
            if (value.type() != d.type() ||
                (value.isDouble() && ((f.contains("min") && value.toDouble() < f["min"].toDouble()) ||
                                      (f.contains("max") && value.toDouble() > f["max"].toDouble()))))
                errors << scope + id + ": invalid " + name + ".";
        }
    }
    return errors;
}
// An instance counts as one node of its graph, so a connection may not loop through it. Its body is
// checked like a graph of its own, and the steps of all instances share the run with the graph's own.
QStringList validate(const Object& g, const Registry& reg) {
    auto issue = structureIssue(g);
    if (!issue.isEmpty())
        return {issue};
    auto errors = levelIssues(g, reg, {}, {});
    int steps = 0;
    for (auto v : g["nodes"].toArray()) {
        const auto n = v.toObject(), c = n["component"].toObject();
        if (!isInstance(n) || !componentIssue(c).isEmpty()) {
            ++steps;
            continue;
        }
        QSet<QString> open;
        for (auto input : c["inputs"].toArray())
            open.insert(nodeId(input.toObject()) + "/" + port(input.toObject()));
        auto body = c["graph"].toObject();
        auto bodyNodes = body["nodes"].toArray();
        for (int i = 0; i < bodyNodes.size(); ++i) {
            auto inner = bodyNodes[i].toObject();
            inner["params"] = detail::controlled(c, inner, n["params"].toObject());
            bodyNodes[i] = inner;
        }
        body["nodes"] = bodyNodes;
        steps += bodyNodes.size();
        errors += levelIssues(body, reg, open, n["id"].toString() + " / ");
    }
    for (auto v : flattened(g)["issues"].toArray())
        errors << v.toString();
    if (steps > 1024)
        errors << QString("The graph runs %1 steps; at most 1024 are supported.").arg(steps);
    errors.removeDuplicates();
    return errors;
}
namespace {
struct Slot {
    enum State { Waiting, Ready, Running, Settled, Failed, Skipped, Cancelled };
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
struct Event {
    enum Kind { Preview, Progress, Done, Failed };
    int node;
    Kind kind;
    QJsonValue value;
    QString reason;
    double number = 0; // a fraction for Progress, a finish time for Done and Failed
};
} // namespace
// A complete return value as {port:value}: the value itself for a contract's single output, an object
// keyed by port for its outputs. Throws when a declared port is missing.
static Object split(const Object& contract, const QJsonValue& value) {
    auto declared = outputsOf(contract);
    if (!contract["outputs"].isObject())
        return declared.isEmpty() ? Object{} : Object{{declared.begin().key(), value}};
    Object ports;
    for (auto name : declared.keys()) {
        if (!value.toObject().contains(name))
            throw std::runtime_error(("Missing output " + name + ".").toStdString());
        ports[name] = value.toObject().value(name);
    }
    return ports;
}
// A provisional value as {port:value}, holding the declared ports it provides.
static Object partialPorts(const Object& contract, const QJsonValue& value) {
    auto declared = outputsOf(contract);
    if (!contract["outputs"].isObject())
        return declared.isEmpty() ? Object{} : Object{{declared.begin().key(), value}};
    Object ports;
    for (auto name : declared.keys())
        if (value.toObject().contains(name))
            ports[name] = value.toObject().value(name);
    return ports;
}
// The calling thread coordinates the run: it alone changes reports, values and the cache and calls the
// observer. Sequential mode invokes each operation inline. Parallel mode starts one thread per running
// step; those threads only post events back.
Object execute(const Object& g, const Registry& reg, const Object& ctx, const std::atomic_bool& stop,
               Observer updates, Cache* cache, ExecutionOptions options) {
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
    struct Group {
        QString id;
        QStringList steps, nodes;
        QList<QStringList> outputs; // {output ID, step, port}
    };
    QList<Group> groups;
    for (auto v : g["nodes"].toArray()) {
        const auto n = v.toObject(), c = n["component"].toObject();
        if (scopes.isEmpty() || !isInstance(n))
            continue;
        Group group{n["id"].toString(), {}, {}, {}};
        QHash<QString, QString> stepOf;
        for (auto i = scopes.begin(); i != scopes.end(); ++i)
            if (i.value().toObject()["instance"] == group.id)
                stepOf[i.value().toObject()["node"].toString()] = i.key();
        for (auto inner : c["graph"].toObject()["nodes"].toArray()) {
            group.nodes << inner.toObject()["id"].toString();
            group.steps << stepOf.value(group.nodes.last());
        }
        for (auto out : c["outputs"].toArray())
            group.outputs << QStringList{out.toObject()["id"].toString(), stepOf.value(nodeId(out.toObject())),
                                         port(out.toObject())};
        groups << group;
    }
    auto named = [&](const QString& step) {
        const auto scope = scopes[step].toObject();
        return scope.isEmpty() ? step : scope["instance"].toString() + " / " + scope["node"].toString();
    };
    // An instance's entry sums up its steps. Its values are the exposed outputs settled so far.
    auto summarize = [&](Object& allReports, Object& allOutputs, Object& allValues) {
        for (auto& group : groups) {
            int settled = 0, reused = 0, open = 0;
            bool failed = false, running = false, cancelled = false, skipped = false, ready = false;
            double fraction = 0, readyMs = -1, startedMs = -1, finishedMs = -1;
            QStringList reasons;
            for (int i = 0; i < group.steps.size(); ++i) {
                const auto r = reports[group.steps[i]].toObject();
                auto status = r["status"].toString();
                failed |= status == "failed";
                running |= status == "running";
                cancelled |= status == "cancelled";
                skipped |= status == "skipped";
                ready |= status == "ready";
                settled += status == "complete" || status == "reused";
                reused += status == "reused";
                open += status == "waiting" || status == "ready" || status == "running";
                fraction += r["fraction"].toDouble();
                if (status == "failed")
                    reasons << group.nodes[i] + ": " + r["reason"].toString();
                if (r["readyMs"].isDouble())
                    readyMs = readyMs < 0 ? r["readyMs"].toDouble() : qMin(readyMs, r["readyMs"].toDouble());
                if (r["startedMs"].isDouble())
                    startedMs = startedMs < 0 ? r["startedMs"].toDouble() : qMin(startedMs, r["startedMs"].toDouble());
                finishedMs = qMax(finishedMs, r["finishedMs"].toDouble(-1));
            }
            const bool all = settled == group.steps.size();
            Object r{{"status", failed      ? "failed"
                                : running   ? "running"
                                : cancelled ? "cancelled"
                                : skipped   ? "skipped"
                                : all       ? (reused == settled ? "reused" : "complete")
                                : settled   ? "running"
                                : ready     ? "ready"
                                            : "waiting"},
                     {"fraction", fraction / group.steps.size()}};
            if (readyMs >= 0)
                r["readyMs"] = readyMs;
            if (startedMs >= 0)
                r["startedMs"] = startedMs;
            if (finishedMs >= 0 && !open)
                r["finishedMs"] = finishedMs;
            if (!reasons.isEmpty())
                r["reason"] = reasons.join(" ");
            else if (skipped && !running && !cancelled)
                r["reason"] = "Upstream step failed.";
            Object ports, previews;
            for (auto& out : group.outputs) {
                const auto produced = values[out[1]].toObject();
                if (produced.contains(out[2]))
                    ports[out[0]] = produced[out[2]];
                const auto inner = reports[out[1]].toObject();
                if (inner.contains("preview")) {
                    const auto partial = partialPorts(contractOf(reg, findNode(steps, out[1])), inner["preview"]);
                    if (partial.contains(out[2]))
                        previews[out[0]] = partial[out[2]];
                }
            }
            if (!previews.isEmpty())
                r["preview"] = previews;
            if (!group.outputs.isEmpty()) {
                if (ports.contains(group.outputs[0][0]))
                    allOutputs[group.id] = ports[group.outputs[0][0]];
            } else if (all)
                allOutputs[group.id] = QJsonValue();
            if (all || !ports.isEmpty())
                allValues[group.id] = ports;
            allReports[group.id] = r;
        }
    };
    auto snapshot = [&] {
        Object allReports = reports, allOutputs = outputs, allValues = values;
        summarize(allReports, allOutputs, allValues);
        return Object{{"id", runId},
                      {"graph", g},
                      {"phase", phase},
                      {"nodes", allReports},
                      {"outputs", allOutputs},
                      {"values", allValues},
                      {"completed", completed},
                      {"total", nodes.size()},
                      {"elapsedMs", now()},
                      {"scopes", scopes},
                      {"diagnostics", Array::fromStringList(issues)}};
    };
    auto publish = [&] {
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
    struct Join {
        std::vector<Slot>& plan;
        std::atomic_bool& abandoned;
        ~Join() {
            abandoned = true;
            for (auto& s : plan)
                if (s.thread)
                    s.thread->wait();
        }
    } join{plan, abandoned};

    QHash<QString, int> index;
    for (int i = 0; i < nodes.size(); ++i) {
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
    for (auto v : steps["edges"].toArray()) {
        auto e = v.toObject(), from = e["from"].toObject(), to = e["to"].toObject();
        auto& s = plan[index[nodeId(to)]];
        s.sources[port(to)] = from;
        if (!s.producers.contains(nodeId(from))) {
            s.producers << nodeId(from);
            plan[index[nodeId(from)]].consumers.push_back(index[s.id]);
        }
    }
    auto report = [&](const Slot& s) { return reports.value(s.id).toObject(); };
    auto makeReady = [&](Slot& s) {
        s.state = Slot::Ready;
        auto r = report(s);
        r["status"] = "ready";
        r["readyMs"] = now();
        reports[s.id] = r;
    };
    for (auto& s : plan) {
        s.pending = s.producers.size();
        reports[s.id] = Object{{"status", "waiting"}};
        if (!s.pending)
            makeReady(s);
    }

    int running = 0, reserved = 0, guarded = 0;
    bool failed = false;
    QSet<QString> held;
    QHash<QString, Object> provisional, derived; // values published by running steps, and previews of later ones
    auto available = [&](const QString& id) {
        if (values.contains(id))
            return values.value(id).toObject();
        return provisional.contains(id) ? provisional.value(id) : derived.value(id);
    };
    // Whether the policy lets this step's code run now, next to the steps already running.
    auto allowed = [&](const Slot& s) {
        if (!s.reentrant && guarded)
            return false;
        for (auto name : s.exclusive)
            if (held.contains(name))
                return false;
        return true;
    };
    // Recompute lightweight downstream views from the latest available values.
    // Preview failures retract only the provisional view. Only terminal invocations populate the cache.
    auto previewDependents = [&](QString producer) {
        QStringList pending{producer};
        while (!pending.isEmpty() && !stop) {
            auto changed = pending.takeFirst();
            for (auto& s : plan) {
                if ((s.state != Slot::Waiting && s.state != Slot::Ready) || !s.producers.contains(changed) ||
                    !s.impl->preview || (parallel && !allowed(s)))
                    continue;
                Object inputs;
                for (auto i = s.sources.begin(); i != s.sources.end(); ++i) {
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
                if (ready) {
                    Object params = defaults(s.impl->descriptor);
                    auto saved = s.node.value("params").toObject();
                    for (auto k : saved.keys())
                        params[k] = saved.value(k);
                    try {
                        view = s.impl->preview(
                            {inputs, params, ctx, [&] { return stop.load(); }, [](QJsonValue) {}});
                    } catch (...) {
                    }
                }
                if (view.isUndefined()) {
                    if (!r.contains("preview"))
                        continue;
                    r.remove("preview");
                    derived.remove(s.id);
                } else {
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
    auto release = [&](Slot& s) {
        if (s.state != Slot::Running)
            return;
        --running;
        reserved -= s.demand;
        guarded -= !s.reentrant;
        for (auto name : s.exclusive)
            held.remove(name);
    };
    // Ends a step with its return value or its failure, then readies or skips its consumers.
    auto finish = [&](Slot& s, bool ok, QJsonValue value, QString reason, QString status, double at) {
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
            try {
                ports = split(s.step->descriptor, value);
            } catch (const std::exception& e) {
                ok = false;
                reason = QString::fromUtf8(e.what());
            }
        if (cancelled) {
            s.state = Slot::Cancelled;
            r["status"] = "cancelled";
        } else if (ok) {
            s.state = Slot::Settled;
            s.fraction = 1;
            r["status"] = status;
            r["fraction"] = 1;
            values[s.id] = ports;
            outputs[s.id] = s.primary.isEmpty() ? value : ports.value(s.primary);
            ++completed;
            if (cache && status != "reused") {
                if (cache->size() >= 256)
                    cache->erase(cache->begin());
                cache->insert(s.key, value);
            }
        } else {
            s.state = Slot::Failed;
            failed = true;
            r["status"] = "failed";
            r["reason"] = reason;
            issues << named(s.id) + ": " + reason;
        }
        reports[s.id] = r;
        // Previews computed from this step's provisional value no longer feed later previews.
        for (std::vector<int> stale = s.consumers; !stale.empty();) {
            auto& c = plan[stale.back()];
            stale.pop_back();
            if (derived.remove(c.id))
                stale.insert(stale.end(), c.consumers.begin(), c.consumers.end());
        }
        if (s.state == Slot::Settled)
            for (int c : s.consumers) {
                if (--plan[c].pending == 0 && plan[c].state == Slot::Waiting)
                    makeReady(plan[c]);
            }
        else if (s.state == Slot::Failed) {
            std::vector<int> pending = s.consumers;
            while (!pending.empty()) {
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
    auto handle = [&](const Event& event) {
        auto& s = plan[event.node];
        if (event.kind == Event::Done || event.kind == Event::Failed) {
            if (s.thread) {
                s.thread->wait();
                s.thread.reset();
            }
            finish(s, event.kind == Event::Done, event.value, event.reason, "complete", event.number);
            return true;
        }
        if (s.state != Slot::Running || stop)
            return false;
        auto r = report(s);
        if (event.kind == Event::Preview) {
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
    auto fits = [&](const Slot& s) {
        if (!parallel)
            return running == 0;
        return reserved + s.demand <= budget && allowed(s);
    };

    publish();
    for (;;) {
        bool changed = false;
        for (int i = 0; i < int(plan.size()) && !stop; ++i) {
            auto& s = plan[i];
            if (s.state != Slot::Ready || !fits(s))
                continue;
            s.inputs = {};
            for (auto p = s.sources.begin(); p != s.sources.end(); ++p)
                s.inputs[p.key()] = values.value(nodeId(p.value())).toObject().value(port(p.value()));
            s.key = QCryptographicHash::hash(
                QJsonDocument(Array{s.node, s.inputs, ctx}).toJson(QJsonDocument::Compact),
                QCryptographicHash::Sha256);
            bool cached = cache && cache->contains(s.key);
            if (cached)
                try {
                    split(s.step->descriptor, cache->value(s.key));
                } catch (const std::exception&) {
                    cached = false; // stored under another declaration of the outputs
                    cache->remove(s.key);
                }
            if (cached) {
                finish(s, true, cache->value(s.key), {}, "reused", now());
                if (parallel)
                    changed = true;
                else
                    publish();
                i = -1; // a settled step may have readied an earlier one
                continue;
            }
            Object params = defaults(s.impl->descriptor);
            auto saved = s.node["params"].toObject();
            for (auto k : saved.keys())
                params[k] = saved[k];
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
            auto post = [&, i](Event::Kind kind, QJsonValue value, QString reason, double number) {
                Event event{i, kind, value, reason, number};
                if (!parallel && std::this_thread::get_id() == coordinator) {
                    bool terminal = kind == Event::Done || kind == Event::Failed;
                    if (terminal) { // first, whatever the operation's own threads posted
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
            auto work = [call, post, invoke = s.impl->invoke, &clock] {
                try {
                    auto value = invoke(call);
                    post(Event::Done, value, {}, clock.nsecsElapsed() / 1e6);
                } catch (const std::exception& e) {
                    post(Event::Failed, {}, QString::fromUtf8(e.what()), clock.nsecsElapsed() / 1e6);
                } catch (...) {
                    post(Event::Failed, {}, "The operation failed with an unknown error.",
                         clock.nsecsElapsed() / 1e6);
                }
            };
            if (parallel) {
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
        for (auto& event : batch) {
            // The state before a step ends is always published, so its last preview can be observed.
            if (changed && (event.kind == Event::Done || event.kind == Event::Failed)) {
                publish();
                changed = false;
            }
            changed |= handle(event);
        }
        if (changed)
            publish();
    }
    bool stalled = false;
    for (auto& s : plan) {
        auto r = report(s);
        if (s.state == Slot::Waiting || s.state == Slot::Ready) {
            stalled = true;
            r["status"] = "cancelled";
        }
        r.remove("preview");
        reports[s.id] = r;
    }
    if (stalled && !stop) {
        issues << "No runnable node.";
        failed = true;
    }
    phase = stop ? "cancelled" : failed ? "failed" : "complete";
    return snapshot();
}
} // namespace smartflow
