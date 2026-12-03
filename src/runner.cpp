#include <smartflow/Flow.h>
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QSet>
#include <QUuid>
namespace smartflow {
static QString nodeId(Object e) { return e["node"].toString(); }
static QString port(Object e) { return e["port"].toString(); }
static QString label(Object r) { return r["id"].toString() + "@" + QString::number(r["version"].toInt()); }
QString wireIssue(const Object& graph, const Registry& reg, Object from, Object to) {
    const auto* src = reg.step(findNode(graph, nodeId(from))["contract"].toObject());
    const auto* dst = reg.step(findNode(graph, nodeId(to))["contract"].toObject());
    Object output = src ? src->descriptor["output"].toObject() : Object{};
    auto input = dst ? dst->descriptor["inputs"].toObject()[port(to)] : QJsonValue();
    if (!input.isString() || output["port"] != port(from) || output["schema"] != input)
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
QStringList validate(const Object& g, const Registry& reg) {
    auto issue = structureIssue(g);
    if (!issue.isEmpty())
        return {issue};
    QStringList errors;
    QSet<QString> ids, connected;
    for (auto v : g["edges"].toArray()) {
        auto e = v.toObject(), to = e["to"].toObject();
        QString dest = nodeId(to) + "/" + port(to);
        if (connected.contains(dest))
            errors << "Multiple connections into " + dest;
        connected.insert(dest);
        auto error = wireIssue(g, reg, e["from"].toObject(), to);
        if (!error.isEmpty())
            errors << error;
    }
    for (auto v : g["nodes"].toArray()) {
        auto n = v.toObject(), contract = n["contract"].toObject(), alg = n["algorithm"].toObject();
        auto id = n["id"].toString();
        if (ids.contains(id))
            errors << "Duplicate node ID " + id;
        ids.insert(id);
        auto* s = reg.step(contract);
        auto* a = reg.algorithm(s, alg);
        if (!s) {
            errors.prepend(id + ": missing contract " + label(contract));
            continue;
        }
        if (!a || !a->invoke) {
            errors.prepend(id + ": missing algorithm " + label(alg));
            continue;
        }
        for (auto name : s->descriptor["inputs"].toObject().keys())
            if (!connected.contains(id + "/" + name) && !s->descriptor["optional"].toArray().contains(name))
                errors << id + ": connect input " + name + ".";
        auto fields = a->descriptor["parameters"].toObject(), params = n["params"].toObject();
        for (auto name : fields.keys()) {
            auto f = fields[name].toObject();
            auto d = f["default"];
            QJsonValue value = params.contains(name) ? params.value(name) : QJsonValue(d);
            if (value.type() != d.type() ||
                (value.isDouble() && ((f.contains("min") && value.toDouble() < f["min"].toDouble()) ||
                                      (f.contains("max") && value.toDouble() > f["max"].toDouble()))))
                errors << id + ": invalid " + name + ".";
        }
    }
    errors.removeDuplicates();
    return errors;
}
Object execute(const Object& g, const Registry& reg, const Object& ctx, const std::atomic_bool& stop,
               Observer updates, Cache* cache) {
    QElapsedTimer clock;
    clock.start();
    auto now = [&] { return clock.nsecsElapsed() / 1e6; };
    auto issues = validate(g, reg);
    Object reports, outputs;
    QString phase = issues.isEmpty() ? "running" : "failed";
    auto runId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    auto snapshot = [&] {
        return Object{{"id", runId},
                      {"graph", g},
                      {"phase", phase},
                      {"nodes", reports},
                      {"outputs", outputs},
                      {"elapsedMs", now()},
                      {"diagnostics", Array::fromStringList(issues)}};
    };
    auto publish = [&] {
        if (updates)
            updates(snapshot());
    };
    if (!issues.isEmpty())
        return snapshot();
    auto nodes = g["nodes"].toArray();
    QMap<QString, Object> deps;
    for (auto v : g["edges"].toArray()) {
        auto e = v.toObject(), to = e["to"].toObject();
        deps[nodeId(to)][port(to)] = nodeId(e["from"].toObject());
    }
    for (auto v : nodes)
        reports[v.toObject()["id"].toString()] = Object{{"status", "waiting"}};
    // Recompute lightweight downstream views from the latest available values.
    // Preview failures retract only the provisional view. Only terminal invocations populate the cache.
    auto previewDependents = [&](QString producer, QJsonValue partial) {
        Object latest = outputs;
        latest[producer] = partial;
        QStringList pending{producer};
        while (!pending.isEmpty() && !stop) {
            auto changed = pending.takeFirst();
            for (auto val : nodes) {
                auto n = val.toObject();
                auto id = n.value("id").toString();
                if (outputs.contains(id))
                    continue;
                auto ports = deps.value(id);
                bool affected = false;
                Object inputs;
                for (auto k : ports.keys()) {
                    auto upstream = ports.value(k).toString();
                    affected |= upstream == changed;
                    if (latest.contains(upstream))
                        inputs[k] = latest.value(upstream);
                }
                if (!affected)
                    continue;
                auto s = reg.step(n.value("contract").toObject());
                auto a = reg.algorithm(s, n.value("algorithm").toObject());
                if (!a->preview)
                    continue;
                bool ready = true;
                for (auto k : s->descriptor.value("inputs").toObject().keys())
                    if (!s->descriptor.value("optional").toArray().contains(k) && !inputs.contains(k))
                        ready = false;
                auto r = reports.value(id).toObject();
                QJsonValue view(QJsonValue::Undefined);
                if (ready) {
                    Object params = defaults(a->descriptor);
                    auto saved = n.value("params").toObject();
                    for (auto k : saved.keys())
                        params[k] = saved.value(k);
                    try {
                        view =
                            a->preview({inputs, params, ctx, [&] { return stop.load(); }, [](QJsonValue) {}});
                    } catch (const std::exception&) {
                    }
                }
                if (view.isUndefined()) {
                    if (!r.contains("preview"))
                        continue;
                    r.remove("preview");
                    latest.remove(id);
                } else {
                    if (latest.contains(id) && latest.value(id) == view)
                        continue;
                    r["preview"] = view;
                    latest[id] = view;
                }
                reports[id] = r;
                if (!pending.contains(id))
                    pending.append(id);
            }
        }
    };
    publish();
    while (outputs.size() < nodes.size() && !stop && phase == "running") {
        Object chosen;
        QString id;
        for (auto v : nodes) {
            auto n = v.toObject();
            auto candidate = n["id"].toString();
            if (outputs.contains(candidate))
                continue;
            bool ready = true;
            for (auto producer : deps.value(candidate))
                ready &= outputs.contains(producer.toString());
            if (!ready)
                continue;
            auto r = reports[candidate].toObject();
            if (!r.contains("readyMs")) {
                r["readyMs"] = now();
                reports[candidate] = r;
            }
            if (chosen.isEmpty()) {
                chosen = n;
                id = candidate;
            }
        }
        if (chosen.isEmpty()) {
            issues << "No runnable node.";
            phase = "failed";
            break;
        }
        Object r = reports[id].toObject(), inputs;
        auto ports = deps.value(id);
        for (auto name : ports.keys())
            inputs[name] = outputs[ports[name].toString()];
        auto* impl = reg.algorithm(reg.step(chosen["contract"].toObject()), chosen["algorithm"].toObject());
        Object params = defaults(impl->descriptor);
        auto saved = chosen["params"].toObject();
        for (auto k : saved.keys())
            params[k] = saved[k];
        const auto key =
            QCryptographicHash::hash(QJsonDocument(Array{chosen, inputs, ctx}).toJson(QJsonDocument::Compact),
                                     QCryptographicHash::Sha256);
        try {
            if (cache && cache->contains(key)) {
                outputs[id] = cache->value(key);
                r["status"] = "reused";
            } else {
                r["status"] = "running";
                r["startedMs"] = now();
                reports[id] = r;
                publish();
                auto value = impl->invoke({inputs, params, ctx, [&] { return stop.load(); },
                                           [&](QJsonValue partial) {
                                               if (!stop) {
                                                   r["preview"] = partial;
                                                   reports[id] = r;
                                                   previewDependents(id, partial);
                                                   publish();
                                               }
                                           }});
                if (!stop) {
                    outputs[id] = value;
                    if (cache) {
                        if (cache->size() >= 256)
                            cache->erase(cache->begin());
                        cache->insert(key, value);
                    }
                }
                r["status"] = stop ? "cancelled" : "complete";
            }
        } catch (const std::exception& e) {
            if (stop)
                r["status"] = "cancelled";
            else {
                phase = "failed";
                r["status"] = "failed";
                r["reason"] = QString::fromUtf8(e.what());
                issues << id + ": " + r["reason"].toString();
            }
        }
        r.remove("preview");
        r["finishedMs"] = now();
        reports[id] = r;
        publish();
    }
    if (stop)
        phase = "cancelled";
    else if (phase == "running")
        phase = "complete";
    for (auto id : reports.keys()) {
        auto r = reports[id].toObject();
        if (r["status"] == "waiting")
            r["status"] = "cancelled";
        r.remove("preview");
        reports[id] = r;
    }
    return snapshot();
}
} // namespace smartflow
