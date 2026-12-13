#include "graphData.h"
#include "graphView.h"

namespace smartflow
{
using detail::GraphView;
using detail::NodeId;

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

QString structureIssue(const Object& graph)
{
    const QString issue{GraphView::shapeIssue(graph)};
    if (!issue.isEmpty())
        return issue;
    return GraphView{graph}.structureIssue();
}
} // namespace smartflow
