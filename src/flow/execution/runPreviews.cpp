#include "runPreviews.h"
#include "../internal.h"
#include "runScheduler.h"

namespace smartflow::detail
{
RunPreviews::RunPreviews(const std::vector<CompiledStep>& steps, const Object& context, const std::atomic_bool& stop,
                         RunnerReport& report, const RunScheduler& scheduler)
    : steps{steps}, context{context}, stop{stop}, report{report}, scheduler{scheduler}
{
}

Object RunPreviews::available(const QString& id) const
{
    const QJsonValue settled{report.settled(id)};
    if (!settled.isUndefined())
        return settled.toObject();
    return provisional.contains(id) ? provisional.value(id) : derived.value(id);
}

QJsonValue RunPreviews::evaluate(const CompiledStep& step) const
{
    Object inputs;
    for (auto source{step.sources.constBegin()}; source != step.sources.constEnd(); ++source)
    {
        const PortEndpoint& endpoint{source.value()};
        const Object ports{available(endpoint.node.value)};
        if (ports.contains(endpoint.port))
            inputs[source.key()] = ports.value(endpoint.port);
    }
    for (auto input{step.ports.inputs.constBegin()}; input != step.ports.inputs.constEnd(); ++input)
        if (!input.value().optional && !inputs.contains(input.key()))
            return QJsonValue::Undefined;
    try
    {
        return step.registration.implementation->preview(
            {inputs, step.params, context, [this] { return stop.load(); }, [](QJsonValue) {}});
    }
    catch (...)
    {
        // A failed preview retracts only the provisional view.
        return QJsonValue::Undefined;
    }
}

bool RunPreviews::refresh(int index)
{
    const CompiledStep& step{steps[index]};
    const QJsonValue previous{report.preview(step.id)};
    // When a resource is busy, retract the old result without invoking the protected callback.
    const QJsonValue view{scheduler.canPreview(index) ? evaluate(step) : QJsonValue{QJsonValue::Undefined}};
    if (view.isUndefined())
    {
        if (previous.isUndefined())
            return false;
        derived.remove(step.id);
    }
    else
    {
        if (previous == view && derived.contains(step.id))
            return false;
        derived[step.id] = outputPorts(step.ports, view);
    }
    report.setPreview(step.id, view);
    return true;
}

void RunPreviews::publish(const CompiledStep& producer, const QJsonValue& value)
{
    report.setPreview(producer.id, value);
    provisional[producer.id] = outputPorts(producer.ports, value);
    QStringList pending{producer.id};
    while (!pending.isEmpty() && !stop)
    {
        const QString changed{pending.takeFirst()};
        // Keep preview callbacks in document order, independent of edge order.
        for (int index{0}; index < int(steps.size()); ++index)
        {
            const CompiledStep& step{steps[index]};
            if (!step.producers.contains(changed) || !step.registration.implementation->preview ||
                !scheduler.awaiting(index))
                continue;
            if (refresh(index) && !pending.contains(step.id))
                pending.append(step.id);
        }
    }
}

void RunPreviews::retire(const CompiledStep& step)
{
    provisional.remove(step.id);
    derived.remove(step.id);
    // Downstream previews remain visible until replaced, but cannot supply later computations.
    for (std::vector<int> stale{step.consumers}; !stale.empty();)
    {
        const CompiledStep& consumer{steps[stale.back()]};
        stale.pop_back();
        if (derived.remove(consumer.id))
            stale.insert(stale.end(), consumer.consumers.begin(), consumer.consumers.end());
    }
}
} // namespace smartflow::detail
