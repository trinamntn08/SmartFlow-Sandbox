#include "graphEdits.h"
#include "../flow/graphTypes.h"
#include <smartflow/graphData.h>
#include <smartflow/validation.h>
#include <utility>

namespace smartflow::graph_edits
{
Object appendNode(Object graph, const Object& node)
{
    auto nodes = graph.value("nodes").toArray();
    nodes.append(node);
    graph["nodes"] = nodes;
    return graph;
}

Object replaceNode(Object graph, const Object& node)
{
    auto nodes = graph.value("nodes").toArray();
    for (qsizetype index{0}; index < nodes.size(); ++index)
        if (nodes.at(index).toObject().value("id") == node.value("id"))
            nodes[index] = node;
    graph["nodes"] = nodes;
    return graph;
}

Object removeNode(Object graph, const QString& id)
{
    Array nodes;
    Array edges;
    for (const QJsonValue& value : graph.value("nodes").toArray())
        if (value.toObject().value("id") != id)
            nodes.append(value);
    for (const QJsonValue& value : graph.value("edges").toArray())
    {
        const detail::GraphEdge edge{detail::GraphEdge::fromJson(value.toObject())};
        if (edge.from.node.value != id && edge.to.node.value != id)
            edges.append(value);
    }
    graph["nodes"] = nodes;
    graph["edges"] = edges;
    return graph;
}

ConnectionEdit connectPorts(Object graph, const Registry& registry, Object from, const Object& to,
                            const Object& previous)
{
    const detail::PortEndpoint source{detail::PortEndpoint::fromJson(from)};
    const detail::PortEndpoint target{detail::PortEndpoint::fromJson(to)};
    const detail::PortEndpoint oldTarget{detail::PortEndpoint::fromJson(previous)};
    Object savedTarget;
    Object savedEdge;
    qsizetype savedIndex{-1};
    Array edges;
    for (const QJsonValue& edgeValue : graph["edges"].toArray())
    {
        const auto edge{edgeValue.toObject()};
        const detail::GraphEdge identity{detail::GraphEdge::fromJson(edge)};
        const bool sameTarget{detail::sameEndpoint(identity.to, target)};
        const bool previousTarget{detail::sameEndpoint(identity.to, oldTarget)};
        if (!sameTarget && !previousTarget)
        {
            edges.append(edgeValue);
            continue;
        }
        if (sameTarget && savedTarget.isEmpty())
            savedTarget = edge["to"].toObject();
        if (detail::sameEndpoint(identity.from, source))
        {
            if (previousTarget)
                from = edge["from"].toObject();
            if (sameTarget && savedIndex < 0)
            {
                savedIndex = edges.size();
                savedEdge = edge;
            }
        }
    }
    graph["edges"] = edges;
    if (!from.isEmpty())
    {
        QString issue{wireIssue(graph, registry, from, to)};
        if (!issue.isEmpty())
            return {{}, issue};
        if (edges.size() >= graphEdgeLimit)
            return {{}, "Connection limit reached."};
        if (savedIndex >= 0)
            edges.insert(savedIndex, savedEdge);
        else
            edges.append(Object{{"from", from}, {"to", savedTarget.isEmpty() ? to : savedTarget}});
        graph["edges"] = edges;
    }
    return {std::move(graph), {}};
}
} // namespace smartflow::graph_edits
