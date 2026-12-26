#include "graphFlattening.h"
#include "component.h"
#include "componentDefinition.h"
#include "graphData.h"
#include <QCryptographicHash>
#include <QHash>
#include <QSet>
#include <utility>

namespace smartflow::detail
{
FlattenedGraph flattenGraph(const GraphView& view)
{
    // Keep the controlled body under its original local IDs for scoped validation.
    const Object& graph{view.json()};
    Array nodes;
    Array edges;
    Object scopes;
    QStringList issues;
    QSet<QString> used;
    QHash<QString, Object> definitions;
    QHash<QString, QHash<QString, QString>> scoped; // instance -> body node -> step ID
    for (const NodeView& node : view.nodes())
        used.insert(node.id().value);
    ComponentBodies bodies(view.nodes().size());
    for (qsizetype index{0}; index < view.nodes().size(); ++index)
    {
        const NodeView& node{view.nodes().at(index)};
        const QString& id{node.id().value};
        if (node.stepType().id != componentStepTypeId)
        {
            nodes.append(node.json());
            continue;
        }
        const Object definition{componentOf(node.json())};
        if (!node.json().contains("component"))
        {
            issues << id + ": " + missingComponentIssue(node.json());
            continue;
        }
        QString issue;
        const std::optional<GraphView> body{checkedComponentBody(definition, issue)};
        if (!body)
        {
            issues << id + ": " + issue;
            continue;
        }
        const bool duplicate{definitions.contains(id)};
        if (duplicate)
            issues << id + ": Duplicate node ID.";
        else
            definitions[id] = definition;
        const Object params{node.params()};
        Array localNodes;
        for (const NodeView& bodyNode : body->nodes())
        {
            Object inner{bodyNode.json()};
            inner["params"] = componentParameters(definition, inner, params);
            localNodes.append(inner);
            if (duplicate)
                continue;
            const QString& local{bodyNode.id().value};
            QString step{id + "." + local};
            if (step.size() > 80)
                step = "c." + QString::fromLatin1(
                                  QCryptographicHash::hash((id + "\n" + local).toUtf8(), QCryptographicHash::Sha256)
                                      .toHex()
                                      .left(40));
            if (used.contains(step))
                issues << "Node ID " + step + " collides with a step of component " + id + ".";
            used.insert(step);
            scoped[id][local] = step;
            inner["id"] = step;
            nodes.append(inner);
            scopes[step] = Object{{"instance", id}, {"node", local}};
        }
        Object localBody{body->json()};
        localBody["nodes"] = localNodes;
        bodies[index].emplace(localBody);
        if (duplicate)
            continue;
        const auto mapped{[&](Object endpointObject, const NodeId& local)
                          {
                              endpointObject["node"] = scoped[id].value(local.value, id + "." + local.value);
                              return endpointObject;
                          }};
        const auto bodyEdges = body->json()["edges"].toArray();
        for (qsizetype i{0}; i < bodyEdges.size(); ++i)
        {
            auto entryObject{bodyEdges.at(i).toObject()};
            const GraphEdge& edge{body->edges().at(i)};
            entryObject["from"] = mapped(entryObject["from"].toObject(), edge.from.node);
            entryObject["to"] = mapped(entryObject["to"].toObject(), edge.to.node);
            edges.append(entryObject);
        }
    }
    // Replace external component ports with the corresponding inner endpoints.
    auto resolve{[&](const Object& saved, const PortEndpoint& end, const char* section, QString kind)
                 {
                     const QString& id{end.node.value};
                     if (!definitions.contains(id))
                         return saved;
                     const Object entryObject{
                         componentInterfaceEntry(definitions.value(id).value(QLatin1String(section)), end.port)};
                     if (entryObject.isEmpty())
                     {
                         issues << QString("%1 has no %2 %3.").arg(id, kind, end.port);
                         return Object{};
                     }
                     const PortEndpoint inner{PortEndpoint::fromJson(entryObject)};
                     return endpoint(scoped[id].value(inner.node.value), inner.port);
                 }};
    const auto savedEdges = graph["edges"].toArray();
    for (qsizetype i{0}; i < savedEdges.size(); ++i)
    {
        auto entryObject{savedEdges.at(i).toObject()};
        const GraphEdge& edge{view.edges().at(i)};
        const Object from{resolve(entryObject["from"].toObject(), edge.from, "outputs", "output")};
        const Object to{resolve(entryObject["to"].toObject(), edge.to, "inputs", "input")};
        if (from.isEmpty() || to.isEmpty())
            continue;
        entryObject["from"] = from;
        entryObject["to"] = to;
        edges.append(entryObject);
    }
    Object flat{graph};
    flat["nodes"] = nodes;
    flat["edges"] = edges;
    issues.removeDuplicates();
    return {std::move(flat), std::move(scopes), std::move(issues), std::move(bodies)};
}

} // namespace smartflow::detail
