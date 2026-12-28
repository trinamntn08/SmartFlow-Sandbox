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
/// @brief The parts of a flat graph while it is built, and what connects its instances from outside.
struct FlatParts
{
    Array nodes;
    Array edges;
    Object scopes;
    QStringList issues;
    QSet<QString> usedIds;
    QHash<QString, Object> definitions;              // by instance
    QHash<QString, QHash<QString, QString>> stepIds; // instance -> body node -> step ID
};

static QString stepIdFor(const QString& instance, const QString& local)
{
    const QString step{instance + "." + local};
    if (step.size() <= graphIdLimit)
        return step;
    const QByteArray hash{QCryptographicHash::hash((instance + "\n" + local).toUtf8(), QCryptographicHash::Sha256)};
    return "c." + QString::fromLatin1(hash.toHex().left(40));
}

static void addStep(FlatParts& flat, const QString& instance, const QString& local, Object inner)
{
    const QString step{stepIdFor(instance, local)};
    if (flat.usedIds.contains(step))
        flat.issues << "Node ID " + step + " collides with a step of component " + instance + ".";
    flat.usedIds.insert(step);
    flat.stepIds[instance][local] = step;
    flat.scopes[step] = Object{{"instance", instance}, {"node", local}};
    inner["id"] = step;
    flat.nodes.append(inner);
}

static void addInnerEdges(FlatParts& flat, const QString& instance, const GraphView& body)
{
    const QHash<QString, QString> stepIds{flat.stepIds.value(instance)};
    const auto mapped = [&](Object endpointObject, const NodeId& local)
    {
        endpointObject["node"] = stepIds.value(local.value, instance + "." + local.value);
        return endpointObject;
    };
    const auto savedEdges = body.json()["edges"].toArray();
    for (qsizetype index{0}; index < savedEdges.size(); ++index)
    {
        auto entryObject{savedEdges.at(index).toObject()};
        const GraphEdge& edge{body.edges().at(index)};
        entryObject["from"] = mapped(entryObject["from"].toObject(), edge.from.node);
        entryObject["to"] = mapped(entryObject["to"].toObject(), edge.to.node);
        flat.edges.append(entryObject);
    }
}

// Adds the steps and connections of one instance. Returns its body with the control values applied, under the
// original local IDs for scoped validation. An unusable component adds only an issue and has no body. An instance
// that repeats an ID is reported and adds no steps, but still has a body to validate.
static std::optional<GraphView> addInstance(FlatParts& flat, const NodeView& node)
{
    const QString& id{node.id().value};
    if (!node.json().contains("component"))
    {
        flat.issues << id + ": " + missingComponentIssue(node.json());
        return {};
    }
    const Object definition{componentOf(node.json())};
    QString issue;
    const std::optional<GraphView> body{checkedComponentBody(definition, issue)};
    if (!body)
    {
        flat.issues << id + ": " + issue;
        return {};
    }
    const bool duplicate{flat.definitions.contains(id)};
    if (duplicate)
        flat.issues << id + ": Duplicate node ID.";
    else
        flat.definitions[id] = definition;
    const Object params{node.params()};
    Array controlledNodes;
    for (const NodeView& bodyNode : body->nodes())
    {
        Object inner{bodyNode.json()};
        inner["params"] = componentParameters(definition, inner, params);
        controlledNodes.append(inner);
        if (!duplicate)
            addStep(flat, id, bodyNode.id().value, inner);
    }
    if (!duplicate)
        addInnerEdges(flat, id, *body);
    Object controlledBody{body->json()};
    controlledBody["nodes"] = controlledNodes;
    return GraphView{controlledBody};
}

// The endpoint of the step behind an instance's port. Returns an endpoint on any other node as it was saved, and
// nothing for a port that the component does not have.
static Object innerEndpoint(FlatParts& flat, const Object& saved, const PortEndpoint& end, const QString& section)
{
    const QString& id{end.node.value};
    if (!flat.definitions.contains(id))
        return saved;
    const Object exposed{componentInterfaceEntry(flat.definitions.value(id).value(section), end.port)};
    if (exposed.isEmpty())
    {
        flat.issues << QString("%1 has no %2 %3.").arg(id, section.chopped(1), end.port);
        return {};
    }
    const PortEndpoint inner{PortEndpoint::fromJson(exposed)};
    return endpoint(flat.stepIds.value(id).value(inner.node.value), inner.port);
}

static void addOuterEdges(FlatParts& flat, const GraphView& view)
{
    const auto savedEdges = view.json()["edges"].toArray();
    for (qsizetype index{0}; index < savedEdges.size(); ++index)
    {
        auto entryObject{savedEdges.at(index).toObject()};
        const GraphEdge& edge{view.edges().at(index)};
        const Object from{innerEndpoint(flat, entryObject["from"].toObject(), edge.from, "outputs")};
        const Object to{innerEndpoint(flat, entryObject["to"].toObject(), edge.to, "inputs")};
        if (from.isEmpty() || to.isEmpty())
            continue;
        entryObject["from"] = from;
        entryObject["to"] = to;
        flat.edges.append(entryObject);
    }
}

FlattenedGraph flattenGraph(const GraphView& view)
{
    FlatParts flat;
    for (const NodeView& node : view.nodes())
        flat.usedIds.insert(node.id().value);
    ComponentBodies bodies(view.nodes().size());
    for (qsizetype index{0}; index < view.nodes().size(); ++index)
    {
        const NodeView& node{view.nodes().at(index)};
        if (node.stepType().id == componentStepTypeId)
            bodies[index] = addInstance(flat, node);
        else
            flat.nodes.append(node.json());
    }
    addOuterEdges(flat, view);
    Object graph{view.json()};
    graph["nodes"] = flat.nodes;
    graph["edges"] = flat.edges;
    flat.issues.removeDuplicates();
    return {std::move(graph), std::move(flat.scopes), std::move(flat.issues), std::move(bodies)};
}
} // namespace smartflow::detail
