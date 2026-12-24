#pragma once
#include <smartflow/types.h>

namespace smartflow
{
class Registry;

namespace graph_edits
{
struct ConnectionEdit
{
    Object graph;
    QString issue;
};

Object appendNode(Object graph, const Object& node);
Object replaceNode(Object graph, const Object& node);
Object removeNode(Object graph, const QString& id);
ConnectionEdit connectPorts(Object graph, const Registry& registry, Object from, const Object& to,
                            const Object& previous);
} // namespace graph_edits
} // namespace smartflow
