#include "graphView.h"
#include "componentDefinition.h"
#include "graphData.h"
#include "internal.h"
#include <QtCore/QSet>

namespace smartflow::detail
{
NodeView::NodeView(const Object& node)
    : document{node}, nodeId{NodeId::fromJson(node["id"])},
      stepTypeRef{VersionedReference::fromJson(node["stepType"].toObject())},
      algorithmRef{VersionedReference::fromJson(node["algorithm"].toObject())}
{
}

GraphView::GraphView(const Object& graph) : document{graph}
{
    const auto nodes{graph["nodes"].toArray()};
    orderedNodes.reserve(nodes.size());
    firstById.reserve(nodes.size());
    for (QJsonValue nodeValue : nodes)
    {
        const auto node{nodeValue.toObject()};
        orderedNodes.append(NodeView{node});
        const NodeId& id{orderedNodes.constLast().id()};
        if (node["id"].isString() && !firstById.contains(id))
            firstById.insert(id, orderedNodes.size() - 1);
    }

    const auto edges{graph["edges"].toArray()};
    orderedEdges.reserve(edges.size());
    for (QJsonValue edgeValue : edges)
        orderedEdges.append(GraphEdge::fromJson(edgeValue.toObject()));
}

qsizetype GraphView::nodeIndex(const NodeId& id) const
{
    return firstById.value(id, -1);
}

const NodeView* GraphView::findNode(const NodeId& id) const
{
    const qsizetype index{nodeIndex(id)};
    return index < 0 ? nullptr : &orderedNodes.at(index);
}

static bool versioned(const VersionedReference& reference)
{
    return identifier(reference.id) && reference.version > 0;
}

static bool validEndpoint(const PortEndpoint& endpoint)
{
    return identifier(endpoint.node.value) && identifier(endpoint.port);
}

static bool boundedJson(QJsonValue value, int depth = 0)
{
    if (depth > 8)
        return false;
    if (value.isObject())
    {
        auto obj{value.toObject()};
        if (obj.size() > 64)
            return false;
        for (auto val : obj)
            if (!boundedJson(val, depth + 1))
                return false;
    }
    if (value.isArray())
    {
        auto arr{value.toArray()};
        if (arr.size() > 64)
            return false;
        for (auto val : arr)
            if (!boundedJson(val, depth + 1))
                return false;
    }
    return true;
}

QString GraphView::shapeIssue(const Object& graph)
{
    if (graph["schemaVersion"] != graphSchemaVersion)
        return QString("Unsupported graph schema version. Expected version %1.").arg(graphSchemaVersion);
    if (!identifier(graph["id"]))
        return "Expected a graph with a valid ID.";
    auto nodes{graph["nodes"].toArray()};
    auto edges{graph["edges"].toArray()};
    if (nodes.isEmpty() || nodes.size() > graphNodeLimit || !graph["edges"].isArray() || edges.size() > graphEdgeLimit)
        return QString("A graph needs 1–%1 nodes and at most %2 edges.").arg(graphNodeLimit).arg(graphEdgeLimit);
    return {};
}

QString GraphView::structureIssue() const
{
    const QString issue{shapeIssue(document)};
    if (!issue.isEmpty())
        return issue;
    for (const NodeView& node : orderedNodes)
    {
        const QJsonValue params{node.json()["params"]};
        if (!versioned(node.stepType()))
            return "A node needs a valid step type ID and version.";
        if (!identifier(node.id().value) || !versioned(node.algorithm()) || !params.isObject() || !boundedJson(params))
            return "Invalid node identity, version or parameters.";
        if (node.stepType().id == componentStepTypeId)
        {
            const QString componentIssue{oldComponentGraphIssue(node.json()["component"].toObject())};
            if (!componentIssue.isEmpty())
                return componentIssue;
        }
    }
    for (const QJsonValue definition : document["components"].toArray())
    {
        const QString componentIssue{oldComponentGraphIssue(definition.toObject())};
        if (!componentIssue.isEmpty())
            return componentIssue;
    }
    for (const GraphEdge& edge : orderedEdges)
        if (!validEndpoint(edge.from) || !validEndpoint(edge.to))
            return "Invalid connection endpoint.";
    return {};
}

GraphConnections::GraphConnections(const GraphView& graph) : edges{graph.edges()}
{
    firstByInput.reserve(edges.size());
    for (qsizetype index{0}; index < edges.size(); ++index)
    {
        const GraphEdge& edge{edges.at(index)};
        // Include endpoints of every edge, even when the node or port is unavailable.
        adjacency[edge.from.node].outgoing.append(index);
        adjacency[edge.to.node].incoming.append(index);
        if (!firstByInput.contains(edge.to))
            firstByInput.insert(edge.to, index);
    }
}

qsizetype GraphConnections::firstIncomingEdge(const PortEndpoint& input) const
{
    return firstByInput.value(input, -1);
}

bool GraphConnections::reaches(const NodeId& from, const NodeId& to) const
{
    QList<NodeId> pending{from};
    QSet<NodeId> visited;
    while (!pending.isEmpty())
    {
        const NodeId id{pending.takeLast()};
        if (id == to)
            return true;
        if (visited.contains(id))
            continue;
        visited.insert(id);
        auto neighbors{adjacency.constFind(id)};
        if (neighbors != adjacency.cend())
            for (qsizetype index : neighbors->outgoing)
                pending.append(edges.at(index).to.node);
    }
    return false;
}

QHash<NodeId, qsizetype> GraphConnections::stronglyConnectedComponents() const
{
    // Finish downstream traversals, then traverse upstream in reverse finish order to assign components.
    QSet<NodeId> visited;
    QList<NodeId> finishOrder;
    const auto finish = [&](const auto& visit, const NodeId& id) -> void
    {
        if (visited.contains(id))
            return;
        visited.insert(id);
        for (qsizetype index : adjacency.constFind(id)->outgoing)
            visit(visit, edges.at(index).to.node);
        finishOrder.append(id);
    };
    for (auto node{adjacency.constBegin()}; node != adjacency.constEnd(); ++node)
        finish(finish, node.key());

    QHash<NodeId, qsizetype> components;
    const auto assign = [&](const auto& visit, const NodeId& id, qsizetype component) -> void
    {
        if (components.contains(id))
            return;
        components.insert(id, component);
        for (qsizetype index : adjacency.constFind(id)->incoming)
            visit(visit, edges.at(index).from.node, component);
    };
    for (qsizetype component{0}; !finishOrder.isEmpty(); ++component)
        assign(assign, finishOrder.takeLast(), component);
    return components;
}
} // namespace smartflow::detail
