#include "validation.h"
#include "component.h"
#include "graphView.h"
#include "internal.h"
#include "stepDescriptors.h"
#include "stepRegistry.h"
#include <QSet>

namespace smartflow
{
using detail::algorithmDescriptor;
using detail::contractPorts;
using detail::ContractPorts;
using detail::GraphEdge;
using detail::GraphView;
using detail::NodeId;
using detail::NodeView;
using detail::PortEndpoint;
using detail::referenceKey;
using detail::StepRegistration;

static QString wireIssue(const GraphView& graph, const Registry& registry, const PortEndpoint& from,
                         const PortEndpoint& to)
{
    const NodeView* source{graph.findNode(from.node)};
    const NodeView* destination{graph.findNode(to.node)};
    const ContractPorts sourcePorts{contractPorts(contractOf(registry, source ? source->json() : Object{}))};
    const ContractPorts destinationPorts{
        contractPorts(contractOf(registry, destination ? destination->json() : Object{}))};
    const QJsonValue output{sourcePorts.outputs.value(from.port)};
    const QJsonValue input{destinationPorts.inputs.value(to.port).schema};
    if (!input.isString() || output != input)
        return QString("%1.%2 is incompatible with %3.%4. Choose matching port types.")
            .arg(from.node.value, from.port, to.node.value, to.port);
    // Search downstream from the destination to prevent a path back to the source.
    QList<NodeId> pending{to.node};
    QSet<NodeId> seen;
    while (!pending.isEmpty())
    {
        const NodeId id{pending.takeLast()};
        if (id == from.node)
            return "This connection would form a cycle through " + id.value + ".";
        if (seen.contains(id))
            continue;
        seen.insert(id);
        for (const GraphEdge& edge : graph.edges())
            if (edge.from.node == id)
                pending.append(edge.to.node);
    }
    return {};
}

QString wireIssue(const Object& graph, const Registry& registry, Object from, Object to)
{
    return wireIssue(GraphView{graph}, registry, PortEndpoint::fromJson(from), PortEndpoint::fromJson(to));
}

// The issues of one level: the graph itself, or the body of a component, whose exposed inputs are open.
static QStringList levelIssues(const GraphView& graph, const Registry& registry, const QSet<QString>& open,
                               const QString& scope)
{
    QStringList errors;
    QSet<NodeId> ids;
    QSet<QString> connected;
    for (const GraphEdge& edge : graph.edges())
    {
        const QString dest{edge.to.node.value + "/" + edge.to.port};
        if (connected.contains(dest))
            errors << "Multiple connections into " + scope + dest;
        connected.insert(dest);
        const QString error{wireIssue(graph, registry, edge.from, edge.to)};
        if (!error.isEmpty())
            errors << scope + error;
    }
    for (const NodeView& node : graph.nodes())
    {
        const Object& json{node.json()};
        const QString& id{node.id().value};
        if (ids.contains(node.id()))
            errors << "Duplicate node ID " + scope + id;
        ids.insert(node.id());
        Object contract;
        Object algorithm;
        if (isInstance(json))
        {
            const auto component{json["component"].toObject()};
            const QString issue{componentIssue(component)};
            if (!issue.isEmpty())
            {
                errors.prepend(scope + id + ": " + issue);
                continue;
            }
            if (node.contract().version != 1)
            {
                errors.prepend(scope + id + ": missing contract " + referenceKey(json["contract"].toObject()));
                continue;
            }
            const auto algorithmRef{json["algorithm"].toObject()};
            if (algorithmRef["id"] != component["id"] || algorithmRef["version"] != component["version"])
            {
                errors.prepend(scope + id + ": component algorithm does not match its embedded definition.");
                continue;
            }
            const GraphView body{component["graph"].toObject()};
            for (QString section : {"inputs", "outputs", "controls"})
                for (auto interfaceValue : component[section].toArray())
                {
                    const auto entry{interfaceValue.toObject()};
                    const NodeView* inner{body.findNode(NodeId::fromJson(entry["node"]))};
                    if (!inner)
                        continue;
                    const bool control{section == "controls"};
                    const Object descriptor{control ? algorithmOf(registry, inner->json())
                                                    : contractOf(registry, inner->json())};
                    if (descriptor.isEmpty())
                        continue; // the body check reports the missing registration
                    const auto member{entry[control ? "param" : "port"].toString()};
                    bool declared;
                    if (control)
                        declared = algorithmDescriptor(descriptor).parameters.contains(member);
                    else if (section == "inputs")
                        declared = contractPorts(descriptor).inputs.contains(member);
                    else
                        declared = contractPorts(descriptor).outputs.contains(member);
                    if (!declared)
                        errors << scope + id + ": component " + section + " " + entry["id"].toString() +
                                      " refers to missing " + inner->id().value + "." + member + ".";
                }
            contract = contractOf(registry, json);
            algorithm = algorithmOf(registry, json);
        }
        else
        {
            const StepRegistration registration{
                detail::resolveRegistration(registry, node.contract(), node.algorithm())};
            if (!registration.step)
            {
                errors.prepend(scope + id + ": missing contract " + referenceKey(json["contract"].toObject()));
                continue;
            }
            if (!registration.implementation || !registration.implementation->invoke)
            {
                errors.prepend(scope + id + ": missing algorithm " + referenceKey(json["algorithm"].toObject()));
                continue;
            }
            contract = registration.step->descriptor;
            algorithm = registration.implementation->descriptor;
        }
        // Check required inputs and parameter values against the resolved implementation.
        const ContractPorts ports{contractPorts(contract)};
        for (auto input{ports.inputs.constBegin()}; input != ports.inputs.constEnd(); ++input)
        {
            const QString target{id + "/" + input.key()};
            if (!input.value().optional && !connected.contains(target) && !open.contains(target))
                errors << scope + id + ": connect input " + input.key() + ".";
        }
        for (const QString& name : algorithmDescriptor(algorithm).invalidParameters(node.params()))
            errors << scope + id + ": invalid " + name + ".";
    }
    return errors;
}

// An instance counts as one node of its graph, so a connection may not loop through it. Its body is
// checked like a graph of its own, and the steps of all instances share the run with the graph's own.
QStringList validate(const Object& graph, const Registry& registry)
{
    QString issue{GraphView::shapeIssue(graph)};
    if (!issue.isEmpty())
        return {issue};
    const GraphView view{graph};
    issue = view.structureIssue();
    if (!issue.isEmpty())
        return {issue};
    QStringList errors{levelIssues(view, registry, {}, {})};
    int steps{0};
    for (const NodeView& node : view.nodes())
    {
        const auto component{node.json()["component"].toObject()};
        if (!isInstance(node.json()) || !componentIssue(component).isEmpty())
        {
            ++steps;
            continue;
        }
        QSet<QString> open;
        for (const QJsonValue input : component["inputs"].toArray())
        {
            const PortEndpoint exposed{PortEndpoint::fromJson(input.toObject())};
            open.insert(exposed.node.value + "/" + exposed.port);
        }
        // Validate the component body with this instance's exposed control overrides applied.
        auto body{component["graph"].toObject()};
        auto bodyNodes{body["nodes"].toArray()};
        const Object params{node.params()};
        for (int i{0}; i < bodyNodes.size(); ++i)
        {
            auto inner{bodyNodes[i].toObject()};
            inner["params"] = detail::controlled(component, inner, params);
            bodyNodes[i] = inner;
        }
        body["nodes"] = bodyNodes;
        steps += bodyNodes.size();
        errors += levelIssues(GraphView{body}, registry, open, node.id().value + " / ");
    }
    for (auto issueValue : flattened(graph)["issues"].toArray())
        errors << issueValue.toString();
    if (steps > 1024)
        errors << QString("The graph runs %1 steps; at most 1024 are supported.").arg(steps);
    errors.removeDuplicates();
    return errors;
}
} // namespace smartflow
