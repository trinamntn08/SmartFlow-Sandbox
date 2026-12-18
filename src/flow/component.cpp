#include "component.h"
#include "graphData.h"
#include "graphView.h"
#include "graphValidation.h"
#include "internal.h"
#include "stepRegistry.h"
#include <QCryptographicHash>
#include <QHash>
#include <QSet>
#include <optional>
#include <utility>

namespace smartflow
{
using detail::fail;
using detail::GraphConnections;
using detail::GraphEdge;
using detail::GraphView;
using detail::identifier;
using detail::NodeId;
using detail::NodeView;
using detail::PortEndpoint;
using detail::VersionedReference;
static const QString instanceStepType{"smartflow.component"};

static QString target(const Object& entryObject, const char* member)
{
    return entryObject["node"].toString() + "/" + entryObject[member].toString();
}

static QString target(const PortEndpoint& endpoint)
{
    return endpoint.node.value + "/" + endpoint.port;
}

static Object withEndpoint(Object original, const PortEndpoint& endpoint)
{
    original["node"] = endpoint.node.value;
    original["port"] = endpoint.port;
    return original;
}

static Object entry(const QJsonValue& list, const QString& id)
{
    for (auto itemValue : list.toArray())
        if (itemValue.toObject()["id"] == id)
            return itemValue.toObject();
    return {};
}

static QString text(const QJsonValue& itemValue)
{
    return itemValue.toString();
}

bool isInstance(const Object& node)
{
    return node["stepType"].toObject()["id"] == instanceStepType;
}

static QString componentBodyIssue(const Object& definition, const GraphView& body)
{
    const QString issue{body.structureIssue()};
    if (!issue.isEmpty())
        return issue;
    for (const NodeView& node : body.nodes())
        if (node.stepType().id == instanceStepType)
            return "A component cannot contain another component.";
    QSet<QString> fed;
    for (const GraphEdge& edge : body.edges())
        fed.insert(target(edge.to));
    for (QString section : {"inputs", "outputs", "controls"})
    {
        if ((definition.contains(section) && !definition[section].isArray()) ||
            definition[section].toArray().size() > 256)
            return "Invalid component interface.";
        const char* member{section == "controls" ? "param" : "port"};
        QSet<QString> ids;
        QSet<QString> targets;
        for (auto itemValue : definition[section].toArray())
        {
            auto entryObject{itemValue.toObject()};
            QString id{text(entryObject["id"])};
            QString where{target(entryObject, member)};
            bool named{section == "controls" ? !text(entryObject[member]).isEmpty() : identifier(entryObject[member])};
            if (!identifier(entryObject["id"]))
                return QString("The %1 name \"%2\" is not valid. Use letters, digits, '.', '_' or '-', "
                               "starting with a letter or digit, up to 80 characters.")
                    .arg(section.chopped(1), id);
            if (!body.findNode(NodeId::fromJson(entryObject["node"])) || !named)
                return "Invalid component interface.";
            if (ids.contains(id))
                return QString("Duplicate component %1 %2.").arg(section.chopped(1), id);
            if (section != "outputs" && targets.contains(where))
                return "The component exposes " + where + " twice.";
            if (section == "inputs" && fed.contains(where))
                return "Component input " + id + " is already connected inside the component.";
            ids.insert(id);
            targets.insert(where);
        }
    }
    return {};
}

static std::optional<GraphView> checkedBody(const Object& definition, QString& issue)
{
    const VersionedReference reference{VersionedReference::fromJson(definition)};
    if (definition["componentVersion"] != 1 || !identifier(reference.id) || reference.version < 1 ||
        definition["title"].toString().trimmed().isEmpty())
    {
        issue = "Expected a version-1 component with a valid ID, version and title.";
        return {};
    }
    const auto body{definition["graph"].toObject()};
    issue = GraphView::shapeIssue(body);
    if (!issue.isEmpty())
        return {};
    GraphView view{body};
    issue = componentBodyIssue(definition, view);
    if (!issue.isEmpty())
        return {};
    return view;
}

QString componentIssue(const Object& definition)
{
    QString issue;
    checkedBody(definition, issue);
    return issue;
}

static Object componentReference(const Object& definition)
{
    const VersionedReference reference{VersionedReference::fromJson(definition)};
    return {{"id", reference.id}, {"version", reference.version}};
}

Object instanceNode(const Object& component, QString nodeId, Object params)
{
    return {{"id", nodeId},
            {"stepType", ref(instanceStepType)},
            {"algorithm", componentReference(component)},
            {"params", params},
            {"component", component}};
}

Object stepTypeOf(const Registry& registry, const Object& node)
{
    if (!isInstance(node))
    {
        const Step* step{registry.step(node["stepType"].toObject())};
        return step ? step->descriptor : Object{};
    }
    const auto definition{node["component"].toObject()};
    QString issue;
    const std::optional<GraphView> body{checkedBody(definition, issue)};
    if (!body)
        return {};
    Object inputs;
    Object outputs;
    Array optional;
    // A port of an unavailable step keeps its place with a null schema, which matches nothing.
    for (auto itemValue : definition["inputs"].toArray())
    {
        const auto entryObject{itemValue.toObject()};
        const PortEndpoint exposed{PortEndpoint::fromJson(entryObject)};
        const NodeView* targetNode{body->findNode(exposed.node)};
        const Object inner{stepTypeOf(registry, targetNode->json())};
        const QJsonValue schema{inner["inputs"].toObject().value(exposed.port)};
        inputs[text(entryObject["id"])] = schema.isString() ? schema : QJsonValue();
        if (inner["optional"].toArray().contains(entryObject["port"]))
            optional.append(entryObject["id"]);
    }
    for (auto itemValue : definition["outputs"].toArray())
    {
        const auto entryObject{itemValue.toObject()};
        const PortEndpoint exposed{PortEndpoint::fromJson(entryObject)};
        const NodeView* targetNode{body->findNode(exposed.node)};
        const QJsonValue schema{outputsOf(stepTypeOf(registry, targetNode->json())).value(exposed.port)};
        outputs[text(entryObject["id"])] = schema.isString() ? schema : QJsonValue();
    }
    Object descriptor{ref(instanceStepType)};
    descriptor["title"] = definition["title"];
    descriptor["inputs"] = inputs;
    descriptor["outputs"] = outputs;
    descriptor["optional"] = optional;
    return descriptor;
}

Object algorithmOf(const Registry& registry, const Object& node)
{
    if (!isInstance(node))
    {
        const Implementation* implementation{
            registry.algorithm(registry.step(node["stepType"].toObject()), node["algorithm"].toObject())};
        return implementation ? implementation->descriptor : Object{};
    }
    const auto definition{node["component"].toObject()};
    QString issue;
    const std::optional<GraphView> body{checkedBody(definition, issue)};
    if (!body)
        return {};
    Object fields;
    for (auto itemValue : definition["controls"].toArray())
    {
        auto entryObject{itemValue.toObject()};
        const NodeView* inner{body->findNode(NodeId::fromJson(entryObject["node"]))};
        auto all{algorithmOf(registry, inner->json())["parameters"].toObject()};
        if (!all.contains(text(entryObject["param"])))
            continue; // the step or its parameter is unavailable here
        auto field{all[text(entryObject["param"])].toObject()};
        const Object saved{inner->params()};
        if (saved.contains(text(entryObject["param"])) &&
            saved[text(entryObject["param"])].type() == field["default"].type())
            field["default"] = saved[text(entryObject["param"])];
        if (!field.contains("label"))
            field["label"] = entryObject["id"];
        fields[text(entryObject["id"])] = field;
    }
    Object descriptor{componentReference(definition)};
    descriptor["title"] = "Component";
    descriptor["parameters"] = fields;
    return descriptor;
}

// Apply instance controls to the saved parameters of one component step.
static Object controlled(const Object& component, const Object& inner, const Object& values)
{
    auto params{inner["params"].toObject()};
    for (auto itemValue : component["controls"].toArray())
    {
        auto entryObject{itemValue.toObject()};
        if (entryObject["node"] == inner["id"] && values.contains(text(entryObject["id"])))
            params[text(entryObject["param"])] = values[text(entryObject["id"])];
    }
    return params;
}

Object flattened(const Object& graph)
{
    return detail::flattenGraph(detail::GraphView{graph}, nullptr);
}

Object detail::flattenGraph(const GraphView& view, ComponentBodies* bodies)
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
    if (bodies)
        bodies->resize(view.nodes().size());
    for (qsizetype index{0}; index < view.nodes().size(); ++index)
    {
        const NodeView& node{view.nodes().at(index)};
        const QString& id{node.id().value};
        if (node.stepType().id != instanceStepType)
        {
            nodes.append(node.json());
            continue;
        }
        const auto definition{node.json()["component"].toObject()};
        QString issue;
        const std::optional<GraphView> body{checkedBody(definition, issue)};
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
            inner["params"] = controlled(definition, inner, params);
            if (bodies)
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
        if (bodies)
        {
            Object local{body->json()};
            local["nodes"] = localNodes;
            (*bodies)[index].emplace(local);
        }
        if (duplicate)
            continue;
        const auto mapped{[&](Object endpointObject, const NodeId& local)
                          {
                              endpointObject["node"] = scoped[id].value(local.value, id + "." + local.value);
                              return endpointObject;
                          }};
        const auto bodyEdges{body->json()["edges"].toArray()};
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
                     const Object entryObject{entry(definitions.value(id).value(QLatin1String(section)), end.port)};
                     if (entryObject.isEmpty())
                     {
                         issues << QString("%1 has no %2 %3.").arg(id, kind, end.port);
                         return Object{};
                     }
                     const PortEndpoint inner{PortEndpoint::fromJson(entryObject)};
                     return endpoint(scoped[id].value(inner.node.value), inner.port);
                 }};
    const auto savedEdges{graph["edges"].toArray()};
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
    return {{"graph", flat}, {"scopes", scopes}, {"issues", Array::fromStringList(issues)}};
}

Object componentCandidates(const Object& graph, const Registry& registry, QStringList chosen)
{
    const GraphView view{graph};
    QSet<QString> inside{chosen.begin(), chosen.end()};
    QSet<QString> fedInside;
    QSet<QString> fedOutside;
    QSet<QString> usedOutside;
    QSet<QString> used;
    for (const GraphEdge& edge : view.edges())
    {
        const bool source{inside.contains(edge.from.node.value)};
        const bool sink{inside.contains(edge.to.node.value)};
        if (sink)
            (source ? fedInside : fedOutside).insert(target(edge.to));
        if (source)
        {
            used.insert(target(edge.from));
            if (!sink)
                usedOutside.insert(target(edge.from));
        }
    }
    QList<Array> rows{QList<Array>(3)}; // inputs, outputs, controls
    for (const NodeView& node : view.nodes())
    {
        const QString& id{node.id().value};
        if (!inside.contains(id) || node.stepType().id == instanceStepType)
            continue;
        Object descriptor{stepTypeOf(registry, node.json())};
        auto inputs{descriptor["inputs"].toObject()};
        Object outputs{outputsOf(descriptor)};
        for (auto port : inputs.keys())
            if (!fedInside.contains(id + "/" + port))
                rows[0].append(Object{{"node", id},
                                      {"port", port},
                                      {"schema", inputs[port]},
                                      {"required", fedOutside.contains(id + "/" + port)},
                                      {"exposed", true}});
        for (auto port : outputs.keys())
        {
            bool required{usedOutside.contains(id + "/" + port)};
            rows[1].append(Object{{"node", id},
                                  {"port", port},
                                  {"schema", outputs[port]},
                                  {"required", required},
                                  {"exposed", required || !used.contains(id + "/" + port)}});
        }
        QStringList names{algorithmOf(registry, node.json())["parameters"].toObject().keys()};
        names.sort();
        for (auto name : names)
            rows[2].append(Object{{"node", id}, {"param", name}, {"exposed", false}});
    }
    // A row is named after its port or parameter, with the node in front when that is not unique.
    for (int section{0}; section < 3; ++section)
    {
        const char* member{section == 2 ? "param" : "port"};
        QHash<QString, int> count;
        for (auto itemValue : rows[section])
            ++count[text(itemValue.toObject()[member])];
        for (int i{0}; i < rows[section].size(); ++i)
        {
            auto row{rows[section][i].toObject()};
            QString name{text(row[member])};
            row["id"] = (count[name] > 1 || !identifier(name) ? text(row["node"]) + "." + name : name).left(80);
            rows[section][i] = row;
        }
    }
    return {{"inputs", rows[0]}, {"outputs", rows[1]}, {"controls", rows[2]}};
}

Object makeComponent(const Object& graph, const Registry& registry, QStringList chosen, QString id, QString title,
                     const Object& choice)
{
    QSet<QString> inside{chosen.begin(), chosen.end()};
    Array nodes;
    Array edges;
    for (auto itemValue : graph["nodes"].toArray())
        if (inside.contains(NodeId::fromJson(itemValue.toObject()["id"]).value))
            nodes.append(itemValue);
    QSet<QString> open;
    for (auto itemValue : graph["edges"].toArray())
    {
        const GraphEdge edge{GraphEdge::fromJson(itemValue.toObject())};
        if (inside.contains(edge.from.node.value) && inside.contains(edge.to.node.value))
        {
            edges.append(itemValue);
            open.insert(target(edge.to));
        }
    }
    Object definition{{"componentVersion", 1},
                      {"id", id},
                      {"version", 1},
                      {"title", title.trimmed()},
                      {"graph",
                       Object{{"schemaVersion", graphSchemaVersion}, {"id", "body"}, {"nodes", nodes}, {"edges", edges}}}};
    for (QString section : {"inputs", "outputs", "controls"})
    {
        const char* member{section == "controls" ? "param" : "port"};
        Array list;
        for (auto itemValue : choice[section].toArray())
        {
            auto row{itemValue.toObject()};
            if (row.contains("exposed") && !row["exposed"].toBool())
                continue;
            list.append(Object{{"id", row["id"]}, {"node", row["node"]}, {member, row[member]}});
            if (section == "inputs")
                open.insert(target(row, "port"));
        }
        definition[section] = list;
    }
    QString issue{componentIssue(definition)};
    if (!issue.isEmpty())
        fail(issue);
    // Every input a step needs is either wired inside the component or exposed.
    for (auto itemValue : nodes)
    {
        const auto node{itemValue.toObject()};
        const NodeId nodeId{NodeId::fromJson(node["id"])};
        const Object descriptor{stepTypeOf(registry, node)};
        for (auto port : descriptor["inputs"].toObject().keys())
            if (!open.contains(nodeId.value + "/" + port) && !descriptor["optional"].toArray().contains(port))
                fail(QString("Expose input %1.%2 or connect it inside the component.").arg(nodeId.value, port));
    }
    return definition;
}

Object collapsed(const Object& graph, QStringList chosen, const Object& component, QString instanceId)
{
    QSet<QString> inside{chosen.begin(), chosen.end()};
    QString issue{componentIssue(component)};
    if (!issue.isEmpty())
        fail(issue);
    if (!identifier(instanceId) || (!findNode(graph, instanceId).isEmpty() && !inside.contains(instanceId)))
        fail("Choose an unused node ID for the component.");
    const auto exposed = [&](const Object& original, const PortEndpoint& end, const char* section)
    {
        for (const QJsonValue& item : component[section].toArray())
        {
            const Object row{item.toObject()};
            if (PortEndpoint::fromJson(row) == end)
                return withEndpoint(original, {{instanceId}, text(row["id"])});
        }
        fail(QString("%1.%2 is connected outside the component and has to be exposed.").arg(end.node.value, end.port));
    };
    Array nodes;
    Array edges;
    bool placed{false};
    for (auto itemValue : graph["nodes"].toArray())
    {
        const bool selected{inside.contains(NodeId::fromJson(itemValue.toObject()["id"]).value)};
        if (!selected)
            nodes.append(itemValue);
        else if (!placed)
            nodes.append(instanceNode(component, instanceId));
        placed |= selected;
    }
    if (!placed)
        fail("Choose the steps the component replaces.");
    for (auto itemValue : graph["edges"].toArray())
    {
        auto entryObject{itemValue.toObject()};
        const GraphEdge edge{GraphEdge::fromJson(entryObject)};
        const bool source{inside.contains(edge.from.node.value)};
        const bool sink{inside.contains(edge.to.node.value)};
        if (source && sink)
            continue;
        if (source)
            entryObject["from"] = exposed(entryObject.value("from").toObject(), edge.from, "outputs");
        if (sink)
            entryObject["to"] = exposed(entryObject.value("to").toObject(), edge.to, "inputs");
        edges.append(entryObject);
    }
    Object out{graph};
    out["nodes"] = nodes;
    out["edges"] = edges;
    // Test only paths that leave and return to the new instance. Other invalid branches can be repaired separately.
    const GraphView proposed{out};
    const GraphConnections connections{proposed};
    const NodeId instance{instanceId};
    for (const GraphEdge& edge : proposed.edges())
        if (edge.from.node == instance && connections.reaches(edge.to.node, instance))
            fail(QString("Creating component %1 would form a cycle through %2.").arg(instanceId, edge.to.node.value));
    return out;
}

Object expanded(const Object& graph, QString instanceId, Object* ids)
{
    const Object instance{findNode(graph, instanceId)};
    if (!isInstance(instance))
        fail(instanceId + " is not a usable component.");
    const auto definition{instance["component"].toObject()};
    QString issue;
    const std::optional<GraphView> bodyView{checkedBody(definition, issue)};
    if (!bodyView)
        fail(instanceId + " is not a usable component: " + issue);
    const auto nodesBefore{graph["nodes"].toArray()};
    QSet<QString> used;
    bool foundInstance{false};
    for (auto itemValue : nodesBefore)
        if (itemValue.toObject()["id"] != instanceId)
            used.insert(NodeId::fromJson(itemValue.toObject()["id"]).value);
        else if (std::exchange(foundInstance, true))
            fail("More than one step has the ID " + instanceId + ".");
    Object fresh; // body node -> node ID in the graph
    Array body;
    const auto params{instance["params"].toObject()};
    for (const NodeView& bodyNode : bodyView->nodes())
    {
        Object inner{bodyNode.json()};
        const QString& local{bodyNode.id().value};
        if (fresh.contains(local))
            fail(instanceId + " has a duplicate component step " + local + ".");
        QString id{local};
        for (int suffix{2}; used.contains(id); ++suffix)
            id = local.left(76) + "-" + QString::number(suffix);
        used.insert(id);
        fresh[local] = id;
        inner["params"] = controlled(definition, inner, params);
        inner["id"] = id;
        body.append(inner);
    }
    Array nodes;
    Array edges;
    for (auto itemValue : nodesBefore)
    {
        if (itemValue.toObject()["id"] != instanceId)
            nodes.append(itemValue);
        else
            for (auto inner : body)
                nodes.append(inner);
    }
    const auto moved = [&](const Object& original, const PortEndpoint& end)
    {
        const NodeId id{NodeId::fromJson(fresh.value(end.node.value))};
        if (id.value.isEmpty())
            fail(instanceId + " connects an unknown component step " + end.node.value + ".");
        return withEndpoint(original, {id, end.port});
    };
    const auto bodyEdges{bodyView->json()["edges"].toArray()};
    for (qsizetype i{0}; i < bodyEdges.size(); ++i)
    {
        auto entryObject{bodyEdges.at(i).toObject()};
        const GraphEdge& edge{bodyView->edges().at(i)};
        entryObject["from"] = moved(entryObject.value("from").toObject(), edge.from);
        entryObject["to"] = moved(entryObject.value("to").toObject(), edge.to);
        edges.append(entryObject);
    }
    const auto exposed = [&](const Object& original, const QString& port, const char* section, const char* direction)
    {
        const Object inner{entry(definition[section], port)};
        if (inner.isEmpty())
            fail(QString("%1 has no exposed %2 %3.").arg(instanceId, direction, port));
        return moved(original, PortEndpoint::fromJson(inner));
    };
    const NodeId instanceNodeId{instanceId};
    for (auto itemValue : graph["edges"].toArray())
    {
        auto entryObject{itemValue.toObject()};
        const GraphEdge edge{GraphEdge::fromJson(entryObject)};
        if (edge.from.node == instanceNodeId)
            entryObject["from"] = exposed(entryObject.value("from").toObject(), edge.from.port, "outputs", "output");
        if (edge.to.node == instanceNodeId)
            entryObject["to"] = exposed(entryObject.value("to").toObject(), edge.to.port, "inputs", "input");
        edges.append(entryObject);
    }
    Object out{graph};
    out["nodes"] = nodes;
    out["edges"] = edges;
    if (ids)
        *ids = fresh;
    return out;
}

Component::Component(Object definition) : definitionData{std::move(definition)} {}

Component Component::fromGraph(const Object& graph, const Registry& registry, QStringList nodes, QString id,
                               QString title, const Object& choice)
{
    return Component{makeComponent(graph, registry, std::move(nodes), std::move(id), std::move(title), choice)};
}

Object Component::definition() const
{
    return definitionData;
}

void Component::replace(Object definition)
{
    definitionData = std::move(definition);
}

QString Component::issue() const
{
    return componentIssue(definitionData);
}

Object Component::instance(QString nodeId, Object params) const
{
    return instanceNode(definitionData, std::move(nodeId), std::move(params));
}

Object Component::collapse(const Object& graph, QStringList nodes, QString instanceId) const
{
    return collapsed(graph, std::move(nodes), definitionData, std::move(instanceId));
}
} // namespace smartflow
