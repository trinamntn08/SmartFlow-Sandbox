#include "runnerReport.h"
#include <smartflow/component.h>
#include <smartflow/graph.h>
#include <QHash>

namespace smartflow::detail
{

// A provisional value as {port:value}, holding the declared ports it provides.
Object partialPorts(const Object& contract, const QJsonValue& value)
{
    auto declared{outputsOf(contract)};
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
    // Map each component's exposed outputs and inner names to the flattened run's step IDs.
    for (auto nodeValue : graph["nodes"].toArray())
    {
        const auto node{nodeValue.toObject()};
        const auto component{node["component"].toObject()};
        if (scopes.isEmpty() || !isInstance(node))
            continue;
        Group group{node["id"].toString(), {}, {}};
        QHash<QString, QString> stepOf;
        for (auto i{scopes.begin()}; i != scopes.end(); ++i)
            if (i.value().toObject()["instance"] == group.id)
                stepOf[i.value().toObject()["node"].toString()] = i.key();
        for (auto inner : component["graph"].toObject()["nodes"].toArray())
        {
            auto name{inner.toObject()["id"].toString()};
            group.steps.append(StepEntry{stepOf.value(name), name});
        }
        for (auto out : component["outputs"].toArray())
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
        int settled{0};
        int reused{0};
        int open{0};
        bool failed{false};
        bool running{false};
        bool cancelled{false};
        bool skipped{false};
        bool ready{false};
        double fraction{0};
        double readyMs{-1};
        double startedMs{-1};
        double finishedMs{-1};
        QStringList reasons;
        for (const auto& step : group.steps)
        {
            const auto report{reports[step.id].toObject()};
            auto status{report["status"].toString()};
            failed |= status == "failed";
            running |= status == "running";
            cancelled |= status == "cancelled";
            skipped |= status == "skipped";
            ready |= status == "ready";
            settled += status == "complete" || status == "reused";
            reused += status == "reused";
            open += status == "waiting" || status == "ready" || status == "running";
            fraction += report["fraction"].toDouble();
            if (status == "failed")
                reasons << step.name + ": " + report["reason"].toString();
            if (report["readyMs"].isDouble())
                readyMs = readyMs < 0 ? report["readyMs"].toDouble() : qMin(readyMs, report["readyMs"].toDouble());
            if (report["startedMs"].isDouble())
                startedMs =
                    startedMs < 0 ? report["startedMs"].toDouble() : qMin(startedMs, report["startedMs"].toDouble());
            finishedMs = qMax(finishedMs, report["finishedMs"].toDouble(-1));
        }
        const bool all{settled == group.steps.size()};
        Object summary{{"status", failed      ? "failed"
                                  : running   ? "running"
                                  : cancelled ? "cancelled"
                                  : skipped   ? "skipped"
                                  : all       ? (reused == settled ? "reused" : "complete")
                                  : settled   ? "running"
                                  : ready     ? "ready"
                                              : "waiting"},
                       {"fraction", fraction / group.steps.size()}};
        if (readyMs >= 0)
            summary["readyMs"] = readyMs;
        if (startedMs >= 0)
            summary["startedMs"] = startedMs;
        if (finishedMs >= 0 && !open)
            summary["finishedMs"] = finishedMs;
        if (!reasons.isEmpty())
            summary["reason"] = reasons.join(" ");
        else if (skipped && !running && !cancelled)
            summary["reason"] = "Upstream step failed.";
        Object ports;
        Object previews;
        for (const auto& out : group.outputs)
        {
            // Keep the existing run's null entries for exposed producers before they settle.
            const auto produced{values[out.step].toObject()};
            if (produced.contains(out.port))
                ports[out.id] = produced[out.port];
            const auto inner{reports[out.step].toObject()};
            if (inner.contains("preview"))
            {
                const auto partial{partialPorts(contractOf(registry, findNode(steps, out.step)), inner["preview"])};
                if (partial.contains(out.port))
                    previews[out.id] = partial[out.port];
            }
        }
        if (!previews.isEmpty())
            summary["preview"] = previews;
        if (!group.outputs.isEmpty())
        {
            if (ports.contains(group.outputs.first().id))
                entries.outputs[group.id] = ports[group.outputs.first().id];
        }
        else if (all)
            entries.outputs[group.id] = QJsonValue();
        if (all || !ports.isEmpty())
            entries.values[group.id] = ports;
        entries.nodes[group.id] = summary;
    }
    return entries;
}

} // namespace smartflow::detail
