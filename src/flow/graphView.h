#pragma once
#include "graphTypes.h"
#include <QtCore/QHash>
#include <QtCore/QList>

namespace smartflow::detail
{
/// @brief Typed fields of a node with its original version-1 JSON.
class NodeView
{
  public:
    explicit NodeView(const Object& node);

    const Object& json() const
    {
        return document;
    }

    const NodeId& id() const
    {
        return nodeId;
    }

    const VersionedReference& contract() const
    {
        return contractRef;
    }

    const VersionedReference& algorithm() const
    {
        return algorithmRef;
    }

    Object params() const
    {
        return document["params"].toObject();
    }

  private:
    Object document;
    NodeId nodeId;
    VersionedReference contractRef;
    VersionedReference algorithmRef;
};

/// @brief A graph snapshot with ordered typed nodes and edges.
class GraphView
{
  public:
    explicit GraphView(const Object& graph);

    const Object& json() const
    {
        return document;
    }

    const QList<NodeView>& nodes() const
    {
        return orderedNodes;
    }

    const QList<GraphEdge>& edges() const
    {
        return orderedEdges;
    }

    qsizetype nodeIndex(const NodeId& id) const;
    const NodeView* findNode(const NodeId& id) const;

    // Check an input graph's version, ID and array bounds before constructing a view.
    static QString shapeIssue(const Object& graph);
    QString structureIssue() const;

  private:
    Object document;
    QList<NodeView> orderedNodes;
    QList<GraphEdge> orderedEdges;
    QHash<NodeId, qsizetype> firstById;
};

/// @brief Adjacency and input producers for the edges of a graph snapshot.
class GraphConnections
{
  public:
    explicit GraphConnections(const GraphView& graph);

    qsizetype firstIncomingEdge(const PortEndpoint& input) const;
    bool reaches(const NodeId& from, const NodeId& to) const;

    // Call after structural validation bounds the number of edges.
    QHash<NodeId, qsizetype> stronglyConnectedComponents() const;

  private:
    struct Adjacency
    {
        QList<qsizetype> incoming;
        QList<qsizetype> outgoing;
    };

    QList<GraphEdge> edges;
    QHash<NodeId, Adjacency> adjacency;
    QHash<PortEndpoint, qsizetype> firstByInput;
};
} // namespace smartflow::detail
