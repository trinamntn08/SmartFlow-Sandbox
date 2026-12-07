#include "component.h"
#include "graphData.h"
#include "internal.h"
#include "stepRegistry.h"
#include <QCryptographicHash>
#include <QHash>
#include <QSet>
#include <utility>

namespace smartflow
{
using detail::controlled;
using detail::fail;
using detail::identifier;
static const QString instanceContract{"smartflow.component"};

static QString target(const Object& entryObject, const char* member)
{
    return entryObject["node"].toString() + "/" + entryObject[member].toString();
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
    return node["contract"].toObject()["id"] == instanceContract;
}

QString componentIssue(const Object& definition)
{
    if (definition["componentVersion"] != 1 || !identifier(definition["id"]) || definition["version"].toInteger() < 1 ||
        definition["title"].toString().trimmed().isEmpty())
        return "Expected a version-1 component with a valid ID, version and title.";
    auto body{definition["graph"].toObject()};
    QString issue{structureIssue(body)};
    if (!issue.isEmpty())
        return issue;
    QSet<QString> nodes;
    QSet<QString> fed;
    for (auto itemValue : body["nodes"].toArray())
    {
        if (isInstance(itemValue.toObject()))
            return "A component cannot contain another component.";
        nodes.insert(text(itemValue.toObject()["id"]));
    }
    for (auto itemValue : body["edges"].toArray())
        fed.insert(target(itemValue.toObject()["to"].toObject(), "port"));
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
            if (!nodes.contains(text(entryObject["node"])) || !named)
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

Object instanceNode(const Object& component, QString nodeId, Object params)
{
    return {{"id", nodeId},
            {"contract", ref(instanceContract)},
            {"algorithm", ref(text(component["id"]), component["version"].toInt())},
            {"params", params},
            {"component", component}};
}

Object contractOf(const Registry& registry, const Object& node)
{
    if (!isInstance(node))
    {
        const Step* step{registry.step(node["contract"].toObject())};
        return step ? step->descriptor : Object{};
    }
    auto definition{node["component"].toObject()};
    if (!componentIssue(definition).isEmpty())
        return {};
    auto body{definition["graph"].toObject()};
    Object inputs;
    Object outputs;
    Array optional;
    // A port of an unavailable step keeps its place with a null schema, which matches nothing.
    for (auto itemValue : definition["inputs"].toArray())
    {
        auto entryObject{itemValue.toObject()};
        Object inner{contractOf(registry, findNode(body, text(entryObject["node"])))};
        QJsonValue schema{inner["inputs"].toObject().value(text(entryObject["port"]))};
        inputs[text(entryObject["id"])] = schema.isString() ? schema : QJsonValue();
        if (inner["optional"].toArray().contains(entryObject["port"]))
            optional.append(entryObject["id"]);
    }
    for (auto itemValue : definition["outputs"].toArray())
    {
        auto entryObject{itemValue.toObject()};
        QJsonValue schema{outputsOf(contractOf(registry, findNode(body, text(entryObject["node"]))))
                              .value(text(entryObject["port"]))};
        outputs[text(entryObject["id"])] = schema.isString() ? schema : QJsonValue();
    }
    Object descriptor{ref(instanceContract)};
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
            registry.algorithm(registry.step(node["contract"].toObject()), node["algorithm"].toObject())};
        return implementation ? implementation->descriptor : Object{};
    }
    auto definition{node["component"].toObject()};
    if (!componentIssue(definition).isEmpty())
        return {};
    Object fields;
    for (auto itemValue : definition["controls"].toArray())
    {
        auto entryObject{itemValue.toObject()};
        Object inner{findNode(definition["graph"].toObject(), text(entryObject["node"]))};
        auto all{algorithmOf(registry, inner)["parameters"].toObject()};
        if (!all.contains(text(entryObject["param"])))
            continue; // the step or its parameter is unavailable here
        auto field{all[text(entryObject["param"])].toObject()};
        auto saved{inner["params"].toObject()};
        if (saved.contains(text(entryObject["param"])) &&
            saved[text(entryObject["param"])].type() == field["default"].type())
            field["default"] = saved[text(entryObject["param"])];
        if (!field.contains("label"))
            field["label"] = entryObject["id"];
        fields[text(entryObject["id"])] = field;
    }
    Object descriptor{ref(text(definition["id"]), definition["version"].toInt())};
    descriptor["title"] = "Component";
    descriptor["parameters"] = fields;
    return descriptor;
}

Object detail::controlled(const Object& component, const Object& inner, const Object& values)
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
    // Expand embedded definitions into runnable steps and retain their instance-to-step mapping.
    Array nodes;
    Array edges;
    Object scopes;
    QStringList issues;
    QSet<QString> used;
    QHash<QString, Object> definitions;
    QHash<QString, QHash<QString, QString>> scoped; // instance -> body node -> step ID
    for (auto itemValue : graph["nodes"].toArray())
        used.insert(text(itemValue.toObject()["id"]));
    for (auto itemValue : graph["nodes"].toArray())
    {
        const auto node{itemValue.toObject()};
        QString id{text(node["id"])};
        if (!isInstance(node))
        {
            nodes.append(node);
            continue;
        }
        auto definition{node["component"].toObject()};
        QString issue{componentIssue(definition)};
        if (!issue.isEmpty() || definitions.contains(id))
        {
            issues << id + ": " + (issue.isEmpty() ? "Duplicate node ID." : issue);
            continue;
        }
        definitions[id] = definition;
        auto body{definition["graph"].toObject()};
        for (auto bodyValue : body["nodes"].toArray())
        {
            auto inner{bodyValue.toObject()};
            QString local{text(inner["id"])};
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
            inner["params"] = controlled(definition, inner, node["params"].toObject());
            inner["id"] = step;
            nodes.append(inner);
            scopes[step] = Object{{"instance", id}, {"node", local}};
        }
        for (auto bodyValue : body["edges"].toArray())
        {
            auto entryObject{bodyValue.toObject()};
            for (auto end : {"from", "to"})
            {
                auto endpointObject{entryObject[end].toObject()};
                QString name{text(endpointObject["node"])};
                endpointObject["node"] = scoped[id].value(name, id + "." + name);
                entryObject[end] = endpointObject;
            }
            edges.append(entryObject);
        }
    }
    // Replace external component ports with the corresponding inner endpoints.
    auto resolve{[&](Object end, const char* section, QString kind)
                 {
                     QString id{text(end["node"])};
                     if (!definitions.contains(id))
                         return end;
                     Object entryObject{entry(definitions.value(id).value(QLatin1String(section)), text(end["port"]))};
                     if (entryObject.isEmpty())
                     {
                         issues << QString("%1 has no %2 %3.").arg(id, kind, text(end["port"]));
                         return Object{};
                     }
                     return endpoint(scoped[id].value(text(entryObject["node"])), text(entryObject["port"]));
                 }};
    for (auto itemValue : graph["edges"].toArray())
    {
        auto entryObject{itemValue.toObject()};
        Object from{resolve(entryObject["from"].toObject(), "outputs", "output")};
        Object to{resolve(entryObject["to"].toObject(), "inputs", "input")};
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
    QSet<QString> inside{chosen.begin(), chosen.end()};
    QSet<QString> fedInside;
    QSet<QString> fedOutside;
    QSet<QString> usedOutside;
    QSet<QString> used;
    for (auto itemValue : graph["edges"].toArray())
    {
        auto from{itemValue.toObject()["from"].toObject()};
        auto to{itemValue.toObject()["to"].toObject()};
        bool source{inside.contains(text(from["node"]))};
        bool sink{inside.contains(text(to["node"]))};
        if (sink)
            (source ? fedInside : fedOutside).insert(target(to, "port"));
        if (source)
        {
            used.insert(target(from, "port"));
            if (!sink)
                usedOutside.insert(target(from, "port"));
        }
    }
    QList<Array> rows{QList<Array>(3)}; // inputs, outputs, controls
    for (auto itemValue : graph["nodes"].toArray())
    {
        auto node{itemValue.toObject()};
        QString id{text(node["id"])};
        if (!inside.contains(id) || isInstance(node))
            continue;
        Object descriptor{contractOf(registry, node)};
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
        QStringList names{algorithmOf(registry, node)["parameters"].toObject().keys()};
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
        if (inside.contains(text(itemValue.toObject()["id"])))
            nodes.append(itemValue);
    for (auto itemValue : graph["edges"].toArray())
        if (inside.contains(text(itemValue.toObject()["from"].toObject()["node"])) &&
            inside.contains(text(itemValue.toObject()["to"].toObject()["node"])))
            edges.append(itemValue);
    Object definition{{"componentVersion", 1},
                      {"id", id},
                      {"version", 1},
                      {"title", title.trimmed()},
                      {"graph", Object{{"schemaVersion", 1}, {"id", "body"}, {"nodes", nodes}, {"edges", edges}}}};
    QSet<QString> open;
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
    for (auto itemValue : edges)
        open.insert(target(itemValue.toObject()["to"].toObject(), "port"));
    for (auto itemValue : nodes)
    {
        Object descriptor{contractOf(registry, itemValue.toObject())};
        for (auto port : descriptor["inputs"].toObject().keys())
            if (!open.contains(text(itemValue.toObject()["id"]) + "/" + port) &&
                !descriptor["optional"].toArray().contains(port))
                fail(QString("Expose input %1.%2 or connect it inside the component.")
                         .arg(text(itemValue.toObject()["id"]), port));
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
    auto exposed{[&](const Object& end, const char* section)
                 {
                     for (auto itemValue : component[section].toArray())
                         if (target(itemValue.toObject(), "port") == target(end, "port"))
                             return endpoint(instanceId, text(itemValue.toObject()["id"]));
                     fail(QString("%1.%2 is connected outside the component and has to be exposed.")
                              .arg(text(end["node"]), text(end["port"])));
                     return Object{};
                 }};
    Array nodes;
    Array edges;
    bool placed{false};
    for (auto itemValue : graph["nodes"].toArray())
    {
        if (!inside.contains(text(itemValue.toObject()["id"])))
            nodes.append(itemValue);
        else if (!placed)
            nodes.append(instanceNode(component, instanceId));
        placed |= inside.contains(text(itemValue.toObject()["id"]));
    }
    if (!placed)
        fail("Choose the steps the component replaces.");
    for (auto itemValue : graph["edges"].toArray())
    {
        auto entryObject{itemValue.toObject()};
        auto from{entryObject["from"].toObject()};
        auto to{entryObject["to"].toObject()};
        bool source{inside.contains(text(from["node"]))};
        bool sink{inside.contains(text(to["node"]))};
        if (source && sink)
            continue;
        if (source)
            entryObject["from"] = exposed(from, "outputs");
        if (sink)
            entryObject["to"] = exposed(to, "inputs");
        edges.append(entryObject);
    }
    Object out{graph};
    out["nodes"] = nodes;
    out["edges"] = edges;
    return out;
}

Object expanded(const Object& graph, QString instanceId, Object* ids)
{
    Object instance{findNode(graph, instanceId)};
    auto definition{instance["component"].toObject()};
    if (!isInstance(instance) || !componentIssue(definition).isEmpty())
        fail(instanceId + " is not a usable component.");
    QSet<QString> used;
    for (auto itemValue : graph["nodes"].toArray())
        if (itemValue.toObject()["id"] != instanceId)
            used.insert(text(itemValue.toObject()["id"]));
    Object fresh; // body node -> node ID in the graph
    Array body;
    for (auto itemValue : definition["graph"].toObject()["nodes"].toArray())
    {
        auto inner{itemValue.toObject()};
        QString local{text(inner["id"])};
        QString id{local};
        for (int suffix{2}; used.contains(id); ++suffix)
            id = local.left(76) + "-" + QString::number(suffix);
        used.insert(id);
        fresh[local] = id;
        inner["params"] = controlled(definition, inner, instance["params"].toObject());
        inner["id"] = id;
        body.append(inner);
    }
    Array nodes;
    Array edges;
    for (auto itemValue : graph["nodes"].toArray())
    {
        if (itemValue.toObject()["id"] != instanceId)
            nodes.append(itemValue);
        else
            for (auto inner : body)
                nodes.append(inner);
    }
    auto moved{[&](const Object& end)
               { return endpoint(fresh.value(text(end["node"])).toString(), text(end["port"])); }};
    for (auto itemValue : definition["graph"].toObject()["edges"].toArray())
    {
        auto entryObject{itemValue.toObject()};
        entryObject["from"] = moved(entryObject["from"].toObject());
        entryObject["to"] = moved(entryObject["to"].toObject());
        edges.append(entryObject);
    }
    for (auto itemValue : graph["edges"].toArray())
    {
        auto entryObject{itemValue.toObject()};
        bool kept{true};
        for (auto end : {"from", "to"})
        {
            auto endpointObject{entryObject[end].toObject()};
            if (endpointObject["node"] != instanceId)
                continue;
            Object inner{
                entry(definition[end == QString("from") ? "outputs" : "inputs"], text(endpointObject["port"]))};
            kept &= !inner.isEmpty();
            entryObject[end] = moved(inner);
        }
        if (kept)
            edges.append(entryObject);
    }
    if (ids)
        *ids = fresh;
    Object out{graph};
    out["nodes"] = nodes;
    out["edges"] = edges;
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
