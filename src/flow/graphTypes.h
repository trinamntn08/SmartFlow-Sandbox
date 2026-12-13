#pragma once
#include <smartflow/types.h>
#include <QtCore/QHashFunctions>
#include <QtCore/QString>

namespace smartflow::detail
{
// These adapters extract values from version-1 JSON. Structure checks validate them separately.
struct NodeId
{
    QString value;

    static NodeId fromJson(const QJsonValue& value)
    {
        return {value.toString()};
    }

    bool operator==(const NodeId& other) const
    {
        return value == other.value;
    }
};

inline size_t qHash(const NodeId& id, size_t seed) noexcept
{
    return ::qHash(id.value, seed);
}

struct PortEndpoint
{
    NodeId node;
    QString port;

    static PortEndpoint fromJson(const Object& endpoint)
    {
        return {NodeId::fromJson(endpoint["node"]), endpoint["port"].toString()};
    }

    bool operator==(const PortEndpoint& other) const
    {
        return node == other.node && port == other.port;
    }
};

inline size_t qHash(const PortEndpoint& endpoint, size_t seed) noexcept
{
    return qHashMulti(seed, endpoint.node, endpoint.port);
}

struct GraphEdge
{
    PortEndpoint from;
    PortEndpoint to;

    static GraphEdge fromJson(const Object& edge)
    {
        return {PortEndpoint::fromJson(edge["from"].toObject()), PortEndpoint::fromJson(edge["to"].toObject())};
    }
};

/// @brief The identity of a contract or algorithm in a graph.
struct VersionedReference
{
    QString id;
    qint64 version{};

    static VersionedReference fromJson(const Object& reference)
    {
        return {reference["id"].toString(), reference["version"].toInteger()};
    }
};
} // namespace smartflow::detail
