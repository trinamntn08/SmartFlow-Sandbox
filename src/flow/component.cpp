#include "component.h"
#include "componentStorage.h"
#include "graphData.h"
#include "graphView.h"
#include "componentDefinition.h"
#include "graphFlattening.h"
#include "internal.h"
#include "stepRegistry.h"
#include <QHash>
#include <QSet>
#include <optional>
#include <utility>

namespace smartflow
{
using detail::checkedComponentBody;
using detail::componentInterfaceEntry;
using detail::componentParameters;
using detail::componentStepTypeId;
using detail::fail;
using detail::GraphConnections;
using detail::GraphEdge;
using detail::GraphView;
using detail::identifier;
using detail::NodeId;
using detail::NodeView;
using detail::PortEndpoint;
using detail::VersionedReference;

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

static QString text(const QJsonValue& itemValue)
{
    return itemValue.toString();
}

bool isInstance(const Object& node)
{
    return node["stepType"].toObject()["id"] == componentStepTypeId;
}

Object componentOf(const Object& node)
{
    if (isInstance(node))
        return node["component"].toObject();
    return {};
}

Array componentSteps(const Object& node)
{
    return componentOf(node)["graph"].toObject()["nodes"].toArray();
}

Array componentOutputs(const Object& node)
{
    return componentOf(node)["outputs"].toArray();
}

QString componentIssue(const Object& definition)
{
    QString issue;
    checkedComponentBody(definition, issue);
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
            {"stepType", ref(componentStepTypeId)},
            {"algorithm", componentReference(component)},
            {"params", params},
            {"component", component}};
}

// The port of a component step that an interface entry exposes, under the entry's own ID. A port of an
// unavailable step keeps its place without a type, which matches nothing.
static Port exposedPort(const Registry& registry, const GraphView& body, const Object& entry, QList<Port> Step::*side)
{
    const PortEndpoint target{PortEndpoint::fromJson(entry)};
    const std::optional<Step> inner{stepOf(registry, body.findNode(target.node)->json())};
    const Port* declared{inner ? findPort((*inner).*side, target.port) : nullptr};
    return {text(entry["id"]), declared ? declared->type : QString{}, declared && declared->optional};
}

std::optional<Step> stepOf(const Registry& registry, const Object& node)
{
    if (!isInstance(node))
    {
        const Step* step{registry.step(node["stepType"].toObject())};
        return step ? std::optional<Step>{*step} : std::nullopt;
    }
    const Object definition{componentOf(node)};
    QString issue;
    const std::optional<GraphView> body{checkedComponentBody(definition, issue)};
    if (!body)
        return {};
    Step step;
    step.id = componentStepTypeId;
    step.title = definition["title"].toString();
    for (auto entry : definition["inputs"].toArray())
        step.inputs.append(exposedPort(registry, *body, entry.toObject(), &Step::inputs));
    for (auto entry : definition["outputs"].toArray())
        step.outputs.append(exposedPort(registry, *body, entry.toObject(), &Step::outputs));
    return step;
}

static void setDefault(ParameterKind& kind, const QJsonValue& value)
{
    if (auto* number = std::get_if<Number>(&kind))
        number->defaultValue = value.toDouble();
    else if (auto* toggle = std::get_if<Toggle>(&kind))
        toggle->defaultValue = value.toBool();
    else if (auto* line = std::get_if<Text>(&kind))
        line->defaultValue = value.toString();
    else if (auto* json = std::get_if<Json>(&kind))
        json->defaultValue = value;
}

static const Parameter* findParameter(const Method& method, const QString& name)
{
    for (const Parameter& parameter : method.parameters)
        if (parameter.name == name)
            return &parameter;
    return nullptr;
}

std::optional<Method> methodOf(const Registry& registry, const Object& node)
{
    if (!isInstance(node))
    {
        const Method* method{registry.method(registry.step(node["stepType"].toObject()), node["algorithm"].toObject())};
        return method ? std::optional<Method>{*method} : std::nullopt;
    }
    const Object definition{componentOf(node)};
    QString issue;
    const std::optional<GraphView> body{checkedComponentBody(definition, issue)};
    if (!body)
        return {};
    Method controls;
    controls.id = definition["id"].toString();
    controls.version = definition["version"].toInteger();
    controls.title = "Component";
    for (auto itemValue : definition["controls"].toArray())
    {
        const auto entry{itemValue.toObject()};
        const NodeView* inner{body->findNode(NodeId::fromJson(entry["node"]))};
        const std::optional<Method> method{methodOf(registry, inner->json())};
        const Parameter* declared{method ? findParameter(*method, text(entry["param"])) : nullptr};
        if (!declared)
            continue; // the step or its parameter is unavailable here
        Parameter control{*declared};
        control.name = text(entry["id"]);
        if (control.label.isEmpty())
            control.label = control.name;
        const QJsonValue saved{inner->params().value(declared->name)};
        if (saved.type() == defaultValue(*declared).type())
            setDefault(control.kind, saved);
        controls.parameters.append(control);
    }
    return controls;
}

Object flattened(const Object& graph)
{
    const detail::FlattenedGraph flat{detail::flattenGraph(GraphView{graphFromFile(graph)})};
    return {{"graph", flat.graph}, {"scopes", flat.scopes}, {"issues", Array::fromStringList(flat.issues)}};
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
        if (!inside.contains(id) || node.stepType().id == componentStepTypeId)
            continue;
        const Step step{stepOf(registry, node.json()).value_or(Step{})};
        for (const Port& port : step.inputs)
            if (!fedInside.contains(id + "/" + port.name))
                rows[0].append(Object{{"node", id},
                                      {"port", port.name},
                                      {"schema", port.type},
                                      {"required", fedOutside.contains(id + "/" + port.name)},
                                      {"exposed", true}});
        for (const Port& port : step.outputs)
        {
            bool required{usedOutside.contains(id + "/" + port.name)};
            rows[1].append(Object{{"node", id},
                                  {"port", port.name},
                                  {"schema", port.type},
                                  {"required", required},
                                  {"exposed", required || !used.contains(id + "/" + port.name)}});
        }
        const Method method{methodOf(registry, node.json()).value_or(Method{})};
        for (const Parameter& parameter : method.parameters)
            rows[2].append(Object{{"node", id}, {"param", parameter.name}, {"exposed", false}});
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
    Object definition{
        {"componentVersion", 1},
        {"id", id},
        {"version", 1},
        {"title", title.trimmed()},
        {"graph", Object{{"schemaVersion", graphSchemaVersion}, {"id", "body"}, {"nodes", nodes}, {"edges", edges}}}};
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
        const Step step{stepOf(registry, node).value_or(Step{})};
        for (const Port& port : step.inputs)
            if (!port.optional && !open.contains(nodeId.value + "/" + port.name))
                fail(QString("Expose input %1.%2 or connect it inside the component.").arg(nodeId.value, port.name));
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

Object expanded(const Object& input, QString instanceId, Object* ids)
{
    const Object graph{graphFromFile(input)};
    const Object instance{findNode(graph, instanceId)};
    if (!isInstance(instance))
        fail(instanceId + " is not a usable component.");
    const Object definition{componentOf(instance)};
    QString issue;
    const std::optional<GraphView> bodyView{checkedComponentBody(definition, issue)};
    if (!bodyView)
        fail(instanceId + " is not a usable component: " + issue);
    const auto nodesBefore = graph["nodes"].toArray();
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
        inner["params"] = componentParameters(definition, inner, params);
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
    const auto bodyEdges = bodyView->json()["edges"].toArray();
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
        const Object inner{componentInterfaceEntry(definition[section], port)};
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
