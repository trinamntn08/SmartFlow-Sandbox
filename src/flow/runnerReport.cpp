#include "runnerReport.h"
#include "internal.h"
#include "component.h"
#include "graphView.h"

namespace smartflow::detail
{

ComponentReports::ComponentReports(const Object& graph, const Object& scopes)
{
    if (scopes.isEmpty())
        return;
    // Map each component's exposed outputs and inner names to the flattened run's step IDs.
    QHash<NodeId, QHash<NodeId, NodeId>> stepsByInstance;
    for (auto scope{scopes.constBegin()}; scope != scopes.constEnd(); ++scope)
    {
        const auto fields{scope.value().toObject()};
        stepsByInstance[NodeId::fromJson(fields["instance"])].insert(NodeId::fromJson(fields["node"]), {scope.key()});
    }
    const GraphView original{graph};
    for (const NodeView& node : original.nodes())
    {
        if (!isInstance(node.json()))
            continue;
        const auto component{node.json()["component"].toObject()};
        Group group{node.id().value, {}, {}};
        const QHash<NodeId, NodeId> stepOf{stepsByInstance.value(node.id())};
        const GraphView body{component["graph"].toObject()};
        for (const NodeView& inner : body.nodes())
            group.steps.append(StepEntry{stepOf.value(inner.id()).value, inner.id().value});
        for (const QJsonValue out : component["outputs"].toArray())
        {
            const auto entry{out.toObject()};
            const PortEndpoint exposed{PortEndpoint::fromJson(entry)};
            group.outputs << ExposedOutput{entry["id"].toString(), {stepOf.value(exposed.node), exposed.port}};
        }
        groups << group;
    }
}

// Project each instance's inner reports onto its exposed outputs and its aggregate status.
ReportEntries ComponentReports::snapshot(const Object& reports, const Object& outputs, const Object& settledValues,
                                         const QHash<NodeId, ContractPorts>& declarations, bool includeUnsettled) const
{
    ReportEntries entries{reports, outputs, settledValues};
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
            const QString& step{out.source.node.value};
            const QString& port{out.source.port};
            const QJsonValue stepValue{settledValues.value(step)};
            if (includeUnsettled && stepValue.isUndefined())
                entries.values[step] = QJsonValue();
            const auto produced{stepValue.toObject()};
            if (produced.contains(port))
                ports[out.id] = produced[port];
            const auto inner{reports[step].toObject()};
            const auto descriptor{declarations.constFind(out.source.node)};
            if (inner.contains("preview") && descriptor != declarations.constEnd())
            {
                const Object partial{outputPorts(descriptor.value(), inner["preview"])};
                if (partial.contains(port))
                    previews[out.id] = partial[port];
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
