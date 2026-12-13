#include "executionPlan.h"
#include "../graphValidation.h"
#include <utility>

namespace smartflow
{
ExecutionPlan::Data::Data(const Object& source, const Registry& registrations)
    : reportPlan{source}, registry{registrations}
{
    detail::ValidatedGraph validated;
    reportPlan.diagnostics = detail::validateGraph(reportPlan.graph, registry, &validated);
    if (!reportPlan.diagnostics.isEmpty())
        return;

    const auto flatScopes{validated.flat.value("scopes").toObject()};
    const detail::GraphView flat{validated.flat.value("graph").toObject()};
    steps.reserve(flat.nodes().size());
    for (const detail::NodeView& node : flat.nodes())
    {
        detail::CompiledStep step;
        step.id = node.id().value;
        const auto scope{flatScopes.value(step.id).toObject()};
        const detail::NodeId instance{detail::NodeId::fromJson(scope["instance"])};
        const detail::NodeId local{scope.isEmpty() ? node.id() : detail::NodeId::fromJson(scope["node"])};
        const detail::ResolvedStep declared{validated.declarations.take({instance, local})};
        if (!declared.registration.step || !declared.registration.implementation)
        {
            reportPlan.diagnostics << "Missing declaration for step " + step.id + ".";
            return;
        }
        step.registration = declared.registration;
        step.ports = declared.ports;
        step.params = declared.algorithm.effectiveParameters(node.params());
        step.policy = declared.algorithm.execution;
        if (scope.isEmpty())
            step.name = step.id;
        else
        {
            step.name = instance.value + " / " + local.value;
            reportPlan.componentProducerPorts.insert(node.id(), step.ports);
        }
        steps.push_back(std::move(step));
    }

    // Multiple ports can depend on one producer. Count it once for readiness and failure propagation.
    for (const detail::GraphEdge& edge : flat.edges())
    {
        const int consumer{static_cast<int>(flat.nodeIndex(edge.to.node))};
        const qsizetype producer{flat.nodeIndex(edge.from.node)};
        if (consumer < 0 || producer < 0)
        {
            reportPlan.diagnostics << "Invalid connection endpoint.";
            return;
        }
        detail::CompiledStep& step{steps[consumer]};
        step.sources[edge.to.port] = edge.from;
        if (!step.producers.contains(edge.from.node.value))
        {
            step.producers << edge.from.node.value;
            steps[producer].consumers.push_back(consumer);
        }
    }
    reportPlan.scopes = flatScopes;
    reportPlan.components = detail::ComponentReports{reportPlan.graph, reportPlan.scopes};
}

ExecutionPlan::ExecutionPlan(const Object& graph, const Registry& registry)
    : data{std::make_shared<const Data>(graph, registry)}
{
}

bool ExecutionPlan::matches(const Object& graph, const Registry& registry) const
{
    // Both maps detach on registration. Equal descriptors alone cannot identify host callables.
    return data && data->registry.entries.isSharedWith(registry.entries) &&
           data->registry.outputValidators.isSharedWith(registry.outputValidators) && data->reportPlan.graph == graph;
}

QStringList ExecutionPlan::diagnostics() const
{
    return data->reportPlan.diagnostics;
}

ExecutionPlan ExecutionPlanCache::prepare(const Object& graph, const Registry& registry)
{
    if (!current || !current->matches(graph, registry))
        current.emplace(graph, registry);
    return *current;
}
} // namespace smartflow
