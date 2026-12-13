#include "graphView.h"
#include "internal.h"

namespace smartflow::detail
{
NodeView::NodeView(const Object& node)
    : document{node}, nodeId{NodeId::fromJson(node["id"])},
      contractRef{VersionedReference::fromJson(node["contract"].toObject())},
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

const NodeView* GraphView::findNode(const NodeId& id) const
{
    auto it{firstById.constFind(id)};
    return it == firstById.cend() ? nullptr : &orderedNodes.at(it.value());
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
    if (graph["schemaVersion"] != 1 || !identifier(graph["id"]))
        return "Expected a version-1 graph with a valid ID.";
    auto nodes{graph["nodes"].toArray()};
    auto edges{graph["edges"].toArray()};
    if (nodes.isEmpty() || nodes.size() > 64 || !graph["edges"].isArray() || edges.size() > 256)
        return "A graph needs 1–64 nodes and at most 256 edges.";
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
        if (!identifier(node.id().value) || !versioned(node.contract()) || !versioned(node.algorithm()) ||
            !params.isObject() || !boundedJson(params))
            return "Invalid node identity, version or parameters.";
    }
    for (const GraphEdge& edge : orderedEdges)
        if (!validEndpoint(edge.from) || !validEndpoint(edge.to))
            return "Invalid connection endpoint.";
    return {};
}
} // namespace smartflow::detail
