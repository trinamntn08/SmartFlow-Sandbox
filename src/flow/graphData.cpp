#include "graphData.h"
#include "graphTypes.h"
#include "internal.h"

namespace smartflow
{
using detail::GraphEdge;
using detail::identifier;
using detail::NodeId;
using detail::PortEndpoint;
using detail::VersionedReference;

Object endpoint(QString node, QString port)
{
    return {{"node", node}, {"port", port}};
}

Object findNode(const Object& graph, QString id)
{
    const NodeId wanted{id};
    for (auto nodeValue : graph["nodes"].toArray())
    {
        const auto node{nodeValue.toObject()};
        const QJsonValue nodeId{node["id"]};
        if (nodeId.isString() && NodeId::fromJson(nodeId) == wanted)
            return node;
    }
    return {};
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

QString structureIssue(const Object& graph)
{
    // Check graph structure and bounds without requiring its operations to be registered.
    if (graph["schemaVersion"] != 1 || !identifier(graph["id"]))
        return "Expected a version-1 graph with a valid ID.";
    auto nodes{graph["nodes"].toArray()};
    auto edges{graph["edges"].toArray()};
    if (nodes.isEmpty() || nodes.size() > 64 || !graph["edges"].isArray() || edges.size() > 256)
        return "A graph needs 1–64 nodes and at most 256 edges.";
    for (auto nodeValue : nodes)
    {
        auto node{nodeValue.toObject()};
        if (!identifier(node["id"]) || !versioned(VersionedReference::fromJson(node["contract"].toObject())) ||
            !versioned(VersionedReference::fromJson(node["algorithm"].toObject())) || !node["params"].isObject() ||
            !boundedJson(node["params"]))
            return "Invalid node identity, version or parameters.";
    }
    for (auto edgeValue : edges)
    {
        const GraphEdge edge{GraphEdge::fromJson(edgeValue.toObject())};
        if (!validEndpoint(edge.from) || !validEndpoint(edge.to))
            return "Invalid connection endpoint.";
    }
    return {};
}
} // namespace smartflow
