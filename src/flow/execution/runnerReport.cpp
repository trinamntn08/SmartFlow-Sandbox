#include "runnerReport.h"
#include "executionPlan.h"
#include "../internal.h"
#include "../component.h"
#include "../componentStorage.h"
#include "../graphView.h"
#include <QUuid>

namespace smartflow::detail
{
struct StatusName
{
    StepStatus status;
    const char* text;
};

static constexpr StatusName statusNames[]{
    {StepStatus::Waiting, "waiting"}, {StepStatus::Ready, "ready"},         {StepStatus::Running, "running"},
    {StepStatus::Reused, "reused"},   {StepStatus::Complete, "complete"},   {StepStatus::Failed, "failed"},
    {StepStatus::Skipped, "skipped"}, {StepStatus::Cancelled, "cancelled"},
};

QString statusText(StepStatus status)
{
    for (const StatusName& name : statusNames)
        if (name.status == status)
            return name.text;
    return {};
}

std::optional<StepStatus> statusFromText(const QString& text)
{
    for (const StatusName& name : statusNames)
        if (text == QLatin1String(name.text))
            return name.status;
    return {};
}

static double earliest(double known, const QJsonValue& time)
{
    if (!time.isDouble())
        return known;
    return known < 0 ? time.toDouble() : qMin(known, time.toDouble());
}

void InstanceSummary::add(const QString& stepName, const Object& report)
{
    ++steps;
    const std::optional<StepStatus> status{statusFromText(report["status"].toString())};
    if (status)
        ++counts[*status];
    if (status == StepStatus::Failed)
        reasons << stepName + ": " + report["reason"].toString();
    fraction += report["fraction"].toDouble();
    readyMs = earliest(readyMs, report["readyMs"]);
    startedMs = earliest(startedMs, report["startedMs"]);
    finishedMs = qMax(finishedMs, report["finishedMs"].toDouble(-1));
}

int InstanceSummary::settledSteps() const
{
    return counts.value(StepStatus::Complete) + counts.value(StepStatus::Reused);
}

bool InstanceSummary::settled() const
{
    return settledSteps() == steps;
}

// The first rule that applies decides:
// 1. A single step decides, in this order: failed, running, cancelled, skipped.
// 2. All steps have settled: reused when every one was reused, otherwise complete.
// 3. Some steps have settled and others still have to start: running.
// 4. No step has started: ready when one of them could start, otherwise waiting.
StepStatus InstanceSummary::status() const
{
    for (const StepStatus deciding :
         {StepStatus::Failed, StepStatus::Running, StepStatus::Cancelled, StepStatus::Skipped})
        if (counts.contains(deciding))
            return deciding;
    if (settled())
        return counts.value(StepStatus::Reused) == steps ? StepStatus::Reused : StepStatus::Complete;
    if (settledSteps() > 0)
        return StepStatus::Running;
    return counts.contains(StepStatus::Ready) ? StepStatus::Ready : StepStatus::Waiting;
}

Object InstanceSummary::report() const
{
    const StepStatus combined{status()};
    Object summary{{"status", statusText(combined)}, {"fraction", fraction / steps}};
    if (readyMs >= 0)
        summary["readyMs"] = readyMs;
    if (startedMs >= 0)
        summary["startedMs"] = startedMs;
    const bool open{counts.contains(StepStatus::Waiting) || counts.contains(StepStatus::Ready) ||
                    counts.contains(StepStatus::Running)};
    if (finishedMs >= 0 && !open)
        summary["finishedMs"] = finishedMs;
    if (combined == StepStatus::Failed)
        summary["reason"] = reasons.join(" ");
    else if (combined == StepStatus::Skipped)
        summary["reason"] = "Upstream step failed.";
    return summary;
}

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
    const GraphView original{graphFromFile(graph)};
    for (const NodeView& node : original.nodes())
    {
        if (!isInstance(node.json()))
            continue;
        Group group{node.id().value, {}, {}};
        const QHash<NodeId, NodeId> stepOf{stepsByInstance.value(node.id())};
        for (const QJsonValue value : componentSteps(node.json()))
        {
            const NodeId inner{NodeId::fromJson(value.toObject()["id"])};
            group.steps.append(StepEntry{stepOf.value(inner).value, inner.value});
        }
        for (const QJsonValue out : componentOutputs(node.json()))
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
                                         const QHash<NodeId, QList<Port>>& stepOutputs, bool includeUnsettled) const
{
    ReportEntries entries{reports, outputs, settledValues};
    for (const auto& group : groups)
    {
        InstanceSummary steps;
        for (const auto& step : group.steps)
            steps.add(step.name, reports[step.id].toObject());
        Object summary{steps.report()};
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
            const auto declared{stepOutputs.constFind(out.source.node)};
            if (inner.contains("preview") && declared != stepOutputs.constEnd())
            {
                const Object partial{outputPorts(declared.value(), inner["preview"])};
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
        else if (steps.settled())
            entries.outputs[group.id] = QJsonValue();
        if (steps.settled() || !ports.isEmpty())
            entries.values[group.id] = ports;
        entries.nodes[group.id] = summary;
    }
    return entries;
}

RunnerReport::RunnerReport(const ReportPlan& plan, qsizetype steps, const QElapsedTimer& clock, const Observer& updates)
    : plan{plan}, clock{clock}, updates{updates}, runId{QUuid::createUuid().toString(QUuid::WithoutBraces)},
      issues{plan.diagnostics}, phase{issues.isEmpty() ? "running" : "failed"},
      total{issues.isEmpty() ? steps : plan.graph["nodes"].toArray().size()}
{
}

double RunnerReport::elapsedMs() const
{
    return clock.nsecsElapsed() / 1e6;
}

QJsonValue RunnerReport::settled(const QString& id) const
{
    return values.value(id);
}

QJsonValue RunnerReport::preview(const QString& id) const
{
    return nodes.value(id).toObject().value("preview");
}

void RunnerReport::setPreview(const QString& id, const QJsonValue& value)
{
    auto node{nodes.value(id).toObject()};
    node.insert("preview", value); // Undefined retracts this preview.
    nodes[id] = node;
}

bool RunnerReport::progress(const QString& id, double fraction)
{
    auto node{nodes.value(id).toObject()};
    const double previous{node.value("fraction").toDouble()};
    if (fraction >= 1)
        fraction = 1;
    // At least one percent forward or the last fraction. NaN fails both comparisons.
    if (!(fraction >= previous + .01) && !(fraction == 1 && previous < 1))
        return false;
    node["fraction"] = fraction;
    nodes[id] = node;
    return true;
}

void RunnerReport::waiting(const QString& id)
{
    nodes[id] = Object{{"status", statusText(StepStatus::Waiting)}};
}

void RunnerReport::ready(const QString& id)
{
    auto node{nodes.value(id).toObject()};
    node["status"] = statusText(StepStatus::Ready);
    node["readyMs"] = elapsedMs();
    nodes[id] = node;
}

void RunnerReport::running(const QString& id)
{
    auto node{nodes.value(id).toObject()};
    node["status"] = statusText(StepStatus::Running);
    node["startedMs"] = elapsedMs();
    node["fraction"] = 0;
    nodes[id] = node;
}

Object RunnerReport::terminal(const QString& id, StepStatus status, double at) const
{
    auto node{nodes.value(id).toObject()};
    node.remove("preview");
    node["status"] = statusText(status);
    if (at >= 0)
        node["finishedMs"] = at;
    return node;
}

void RunnerReport::settle(const CompiledStep& step, const QJsonValue& value, const Object& ports, bool reused,
                          double at)
{
    Object node{terminal(step.id, reused ? StepStatus::Reused : StepStatus::Complete, at)};
    node["fraction"] = 1;
    nodes[step.id] = node;
    values[step.id] = ports;
    // The first declared output stands for the step.
    const QList<Port>& declared{step.registration.step->outputs};
    outputs[step.id] = declared.isEmpty() ? value : ports.value(declared.first().name);
    ++completed;
}

void RunnerReport::fail(const CompiledStep& step, const QString& reason, double at)
{
    Object node{terminal(step.id, StepStatus::Failed, at)};
    node["reason"] = reason;
    nodes[step.id] = node;
    issues << step.name + ": " + reason;
}

void RunnerReport::cancel(const QString& id, double at)
{
    nodes[id] = terminal(id, StepStatus::Cancelled, at);
}

void RunnerReport::skip(const QString& id)
{
    Object node{terminal(id, StepStatus::Skipped, -1)};
    node["reason"] = "Upstream step failed.";
    nodes[id] = node;
}

void RunnerReport::publish()
{
    if (updates)
    {
        updates(snapshot());
        observed = true;
    }
}

Object RunnerReport::finish(bool stalled, bool stopped)
{
    if (stalled && !stopped)
        issues << "No runnable node.";
    phase = stopped ? "cancelled" : issues.isEmpty() ? "complete" : "failed";
    return snapshot();
}

Object RunnerReport::snapshot() const
{
    // Only observed runs include null entries for unsettled producers after the first snapshot.
    const ReportEntries entries{plan.components.snapshot(nodes, outputs, values, plan.componentStepOutputs, observed)};
    return {{"id", runId},
            {"graph", plan.graph},
            {"phase", phase},
            {"nodes", entries.nodes},
            {"outputs", entries.outputs},
            {"values", entries.values},
            {"completed", completed},
            {"total", total},
            {"elapsedMs", elapsedMs()},
            {"scopes", plan.scopes},
            {"diagnostics", Array::fromStringList(issues)}};
}
} // namespace smartflow::detail
