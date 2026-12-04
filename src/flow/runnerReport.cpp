#include "runnerReport.h"
#include <QHash>

namespace smartflow::detail
{

// A provisional value as {port:value}, holding the declared ports it provides.
Object partialPorts(const Object& contract, const QJsonValue& value)
{
    auto declared = outputsOf(contract);
    if (!contract["outputs"].isObject())
        return declared.isEmpty() ? Object{} : Object{{declared.begin().key(), value}};
    Object ports;
    for (auto name : declared.keys())
        if (value.toObject().contains(name))
            ports[name] = value.toObject().value(name);
    return ports;
}

ComponentReports::ComponentReports(const Object& graph, const Object& steps, const Object& scopes,
                                   const Registry& registry)
    : steps(steps), registry(registry)
{
    for (auto v : graph["nodes"].toArray())
    {
        const auto n = v.toObject(), c = n["component"].toObject();
        if (scopes.isEmpty() || !isInstance(n))
            continue;
        Group group{n["id"].toString(), {}, {}};
        QHash<QString, QString> stepOf;
        for (auto i = scopes.begin(); i != scopes.end(); ++i)
            if (i.value().toObject()["instance"] == group.id)
                stepOf[i.value().toObject()["node"].toString()] = i.key();
        for (auto inner : c["graph"].toObject()["nodes"].toArray())
        {
            auto name = inner.toObject()["id"].toString();
            group.steps.append(StepEntry{stepOf.value(name), name});
        }
        for (auto out : c["outputs"].toArray())
            group.outputs << ExposedOutput{out.toObject()["id"].toString(),
                                           stepOf.value(out.toObject()["node"].toString()),
                                           out.toObject()["port"].toString()};
        groups << group;
    }
}

// Project each instance's inner reports onto its exposed outputs and its aggregate status.
ReportEntries ComponentReports::snapshot(Object& reports, const Object& outputs, Object& values) const
{
    ReportEntries entries{reports, outputs, values};
    for (const auto& group : groups)
    {
        int settled = 0, reused = 0, open = 0;
        bool failed = false, running = false, cancelled = false, skipped = false, ready = false;
        double fraction = 0, readyMs = -1, startedMs = -1, finishedMs = -1;
        QStringList reasons;
        for (const auto& step : group.steps)
        {
            const auto r = reports[step.id].toObject();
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
                reasons << step.name + ": " + r["reason"].toString();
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
        for (const auto& out : group.outputs)
        {
            // Keep the existing run's null entries for exposed producers before they settle.
            const auto produced = values[out.step].toObject();
            if (produced.contains(out.port))
                ports[out.id] = produced[out.port];
            const auto inner = reports[out.step].toObject();
            if (inner.contains("preview"))
            {
                const auto partial = partialPorts(contractOf(registry, findNode(steps, out.step)), inner["preview"]);
                if (partial.contains(out.port))
                    previews[out.id] = partial[out.port];
            }
        }
        if (!previews.isEmpty())
            r["preview"] = previews;
        if (!group.outputs.isEmpty())
        {
            if (ports.contains(group.outputs.first().id))
                entries.outputs[group.id] = ports[group.outputs.first().id];
        }
        else if (all)
            entries.outputs[group.id] = QJsonValue();
        if (all || !ports.isEmpty())
            entries.values[group.id] = ports;
        entries.nodes[group.id] = r;
    }
    return entries;
}

} // namespace smartflow::detail
