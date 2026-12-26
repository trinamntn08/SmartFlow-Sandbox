#include "validation.h"
#include "component.h"
#include "componentDefinition.h"
#include "componentStorage.h"
#include "graphData.h"
#include "graphValidation.h"
#include "internal.h"
#include "stepRegistration.h"
#include "stepRegistry.h"
#include <QSet>
#include <optional>
#include <utility>

namespace smartflow
{
using detail::GraphConnections;
using detail::GraphEdge;
using detail::GraphView;
using detail::NodeId;
using detail::NodeView;
using detail::PortEndpoint;
using detail::referenceKey;
using detail::StepRegistration;

// A missing step has no ports.
static QString wireTypeIssue(const GraphEdge& edge, const Step* source, const Step* destination)
{
    const Port* output{source ? findPort(source->outputs, edge.from.port) : nullptr};
    const Port* input{destination ? findPort(destination->inputs, edge.to.port) : nullptr};
    if (!output || !input || input->type.isEmpty() || output->type != input->type)
        return QString("%1.%2 is incompatible with %3.%4. Choose matching port types.")
            .arg(edge.from.node.value, edge.from.port, edge.to.node.value, edge.to.port);
    return {};
}

static QString cycleIssue(const NodeId& source)
{
    return "This connection would form a cycle through " + source.value + ".";
}

QString wireIssue(const Object& graph, const Registry& registry, Object from, Object to)
{
    const GraphView view{graphFromFile(graph)};
    const GraphEdge proposed{PortEndpoint::fromJson(from), PortEndpoint::fromJson(to)};
    const NodeView* source{view.findNode(proposed.from.node)};
    const NodeView* destination{view.findNode(proposed.to.node)};
    const std::optional<Step> sourceStep{source ? stepOf(registry, source->json()) : std::nullopt};
    const std::optional<Step> destinationStep{destination ? stepOf(registry, destination->json()) : std::nullopt};
    const QString typeIssue{
        wireTypeIssue(proposed, sourceStep ? &*sourceStep : nullptr, destinationStep ? &*destinationStep : nullptr)};
    if (!typeIssue.isEmpty())
        return typeIssue;
    if (GraphConnections{view}.reaches(proposed.to.node, proposed.from.node))
        return cycleIssue(proposed.from.node);
    return {};
}

/// @brief What one node declares: the registered step, or the exposed interface of a component instance.
struct NodeDeclaration
{
    std::optional<Step> step;
    StepRegistration registration; // empty for an instance
};

static QList<NodeDeclaration> resolveDeclarations(const GraphView& graph, const Registry& registry)
{
    QList<NodeDeclaration> declarations;
    declarations.reserve(graph.nodes().size());
    for (const NodeView& node : graph.nodes())
    {
        NodeDeclaration declared{stepOf(registry, node.json()), {}};
        if (!isInstance(node.json()))
            declared.registration = detail::resolveRegistration(registry, node.stepType(), node.method());
        declarations.append(std::move(declared));
    }
    return declarations;
}

static QStringList connectionIssues(const GraphView& graph, const GraphConnections& connections,
                                    const QList<NodeDeclaration>& declarations, const QString& scope)
{
    const QHash<NodeId, qsizetype> components{connections.stronglyConnectedComponents()};
    const auto stepAt = [&](const NodeId& id) -> const Step*
    {
        const qsizetype index{graph.nodeIndex(id)};
        return index >= 0 && declarations.at(index).step ? &*declarations.at(index).step : nullptr;
    };

    QStringList errors;
    for (qsizetype index{0}; index < graph.edges().size(); ++index)
    {
        const GraphEdge& edge{graph.edges().at(index)};
        if (connections.firstIncomingEdge(edge.to) != index)
            errors << "Multiple connections into " + scope + edge.to.node.value + "/" + edge.to.port;
        const QString error{wireTypeIssue(edge, stepAt(edge.from.node), stepAt(edge.to.node))};
        if (!error.isEmpty())
            errors << scope + error;
        else if (components.value(edge.from.node) == components.value(edge.to.node))
            errors << scope + cycleIssue(edge.from.node);
    }
    return errors;
}

static QString registrationIssue(const NodeView& node, const StepRegistration& registration)
{
    if (!registration.step)
        return "missing step type " + referenceKey(node.json()["stepType"].toObject());
    if (!registration.method || !registration.method->run)
        return "missing algorithm " + referenceKey(node.json()["algorithm"].toObject());
    return {};
}

static QString instanceIssue(const NodeView& node, const Object& component)
{
    if (!node.json().contains("component"))
        return detail::missingComponentIssue(node.json());
    const QString issue{componentIssue(component)};
    if (!issue.isEmpty())
        return issue;
    if (node.stepType().version != 1)
        return "missing step type " + referenceKey(node.json()["stepType"].toObject());
    const auto method{node.json()["algorithm"].toObject()};
    if (method["id"] != component["id"] || method["version"] != component["version"])
        return "component algorithm does not match its embedded definition.";
    return {};
}

static QStringList interfaceIssues(const Object& component, const Registry& registry, const QString& prefix)
{
    QStringList errors;
    const GraphView body{component["graph"].toObject()};
    for (QString section : {"inputs", "outputs", "controls"})
        for (const QJsonValue interfaceValue : component[section].toArray())
        {
            const auto entry{interfaceValue.toObject()};
            const NodeView* inner{body.findNode(NodeId::fromJson(entry["node"]))};
            if (!inner)
                continue;
            const bool control{section == "controls"};
            const auto member{entry[control ? "param" : "port"].toString()};
            bool declared{false};
            if (control)
            {
                const std::optional<Method> method{methodOf(registry, inner->json())};
                if (!method)
                    continue; // the body check reports the missing registration
                declared = defaults(*method).contains(member);
            }
            else
            {
                const std::optional<Step> step{stepOf(registry, inner->json())};
                if (!step)
                    continue;
                declared = findPort(section == "inputs" ? step->inputs : step->outputs, member);
            }
            if (!declared)
                errors << prefix + "component " + section + " " + entry["id"].toString() + " refers to missing " +
                              inner->id().value + "." + member + ".";
        }
    return errors;
}

static QStringList requiredInputIssues(const NodeId& id, const QList<Port>& inputs, const GraphConnections& connections,
                                       const QSet<PortEndpoint>& open, const QString& prefix)
{
    QStringList errors;
    for (const Port& input : inputs)
    {
        const PortEndpoint target{id, input.name};
        if (!input.optional && connections.firstIncomingEdge(target) < 0 && !open.contains(target))
            errors << prefix + "connect input " + input.name + ".";
    }
    return errors;
}

static QStringList parameterIssues(const Method& method, const Object& params, const QString& prefix)
{
    QStringList errors;
    for (const QString& name : detail::invalidParameters(method, params))
        errors << prefix + "invalid " + name + ".";
    return errors;
}

// The issues of one level: the graph itself, or the body of a component, whose exposed inputs are open.
static QStringList levelIssues(const GraphView& graph, const Registry& registry, const QSet<PortEndpoint>& open,
                               const NodeId& instance, detail::ValidatedGraph* result)
{
    const QString scope{instance.value.isEmpty() ? QString{} : instance.value + " / "};
    const GraphConnections connections{graph};
    const QList<NodeDeclaration> declarations{resolveDeclarations(graph, registry)};
    QStringList errors{connectionIssues(graph, connections, declarations, scope)};
    for (qsizetype index{0}; index < graph.nodes().size(); ++index)
    {
        const NodeView& node{graph.nodes().at(index)};
        const NodeDeclaration& declared{declarations.at(index)};
        const QString prefix{scope + node.id().value + ": "};
        if (graph.nodeIndex(node.id()) != index)
            errors << "Duplicate node ID " + scope + node.id().value;
        std::optional<Method> method;
        if (isInstance(node.json()))
        {
            const Object component{componentOf(node.json())};
            const QString issue{instanceIssue(node, component)};
            if (!issue.isEmpty())
            {
                errors.prepend(prefix + issue);
                continue;
            }
            errors += interfaceIssues(component, registry, prefix);
            method = methodOf(registry, node.json());
        }
        else
        {
            const QString issue{registrationIssue(node, declared.registration)};
            if (!issue.isEmpty())
            {
                errors.prepend(prefix + issue);
                continue;
            }
            method = *declared.registration.method;
            if (result)
                result->registrations.insert({instance, node.id()}, declared.registration);
        }
        if (declared.step)
            errors += requiredInputIssues(node.id(), declared.step->inputs, connections, open, prefix);
        if (method)
            errors += parameterIssues(*method, node.params(), prefix);
    }
    return errors;
}

// An instance counts as one node of its graph, so a connection may not loop through it. Its body is
// checked like a graph of its own, and the steps of all instances share the run with the graph's own.
QStringList detail::validateGraph(const Object& graph, const Registry& registry, ValidatedGraph* result)
{
    QString issue{GraphView::shapeIssue(graph)};
    if (!issue.isEmpty())
        return {issue};
    const GraphView view{graphFromFile(graph)};
    issue = view.structureIssue();
    if (!issue.isEmpty())
        return {issue};
    QStringList errors{levelIssues(view, registry, {}, {}, result)};
    FlattenedGraph flat{flattenGraph(view)};
    int steps{0};
    for (qsizetype index{0}; index < view.nodes().size(); ++index)
    {
        const NodeView& node{view.nodes().at(index)};
        const std::optional<GraphView>& body{flat.bodies.at(index)};
        if (!body)
        {
            ++steps;
            continue;
        }
        const Object component{componentOf(node.json())};
        QSet<PortEndpoint> open;
        for (const QJsonValue input : component["inputs"].toArray())
            open.insert(PortEndpoint::fromJson(input.toObject()));
        steps += body->nodes().size();
        errors += levelIssues(*body, registry, open, node.id(), result);
    }
    errors += flat.issues;
    if (steps > graphStepLimit)
        errors << QString("The graph runs %1 steps; at most %2 are supported.").arg(steps).arg(graphStepLimit);
    errors.removeDuplicates();
    if (result && errors.isEmpty())
        result->flat = std::move(flat);
    return errors;
}

QStringList validate(const Object& graph, const Registry& registry)
{
    return detail::validateGraph(graph, registry, nullptr);
}
} // namespace smartflow
