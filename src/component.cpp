#include "internal.h"
#include <QCryptographicHash>
#include <QHash>
#include <QSet>
namespace smartflow {
using detail::controlled;
using detail::fail;
using detail::identifier;
static const QString instanceContract = "smartflow.component";
static QString target(const Object& e, const char* member) {
    return e["node"].toString() + "/" + e[member].toString();
}
static Object entry(const QJsonValue& list, const QString& id) {
    for (auto v : list.toArray())
        if (v.toObject()["id"] == id)
            return v.toObject();
    return {};
}
static QString text(const QJsonValue& v) { return v.toString(); }
bool isInstance(const Object& node) { return node["contract"].toObject()["id"] == instanceContract; }
QString componentIssue(const Object& c) {
    if (c["componentVersion"] != 1 || !identifier(c["id"]) || c["version"].toInteger() < 1 ||
        c["title"].toString().trimmed().isEmpty())
        return "Expected a version-1 component with a valid ID, version and title.";
    auto body = c["graph"].toObject();
    auto issue = structureIssue(body);
    if (!issue.isEmpty())
        return issue;
    QSet<QString> nodes, fed;
    for (auto v : body["nodes"].toArray()) {
        if (isInstance(v.toObject()))
            return "A component cannot contain another component.";
        nodes.insert(text(v.toObject()["id"]));
    }
    for (auto v : body["edges"].toArray())
        fed.insert(target(v.toObject()["to"].toObject(), "port"));
    for (QString section : {"inputs", "outputs", "controls"}) {
        if ((c.contains(section) && !c[section].isArray()) || c[section].toArray().size() > 256)
            return "Invalid component interface.";
        auto member = section == "controls" ? "param" : "port";
        QSet<QString> ids, targets;
        for (auto v : c[section].toArray()) {
            auto e = v.toObject();
            auto id = text(e["id"]), where = target(e, member);
            bool named = section == "controls" ? !text(e[member]).isEmpty() : identifier(e[member]);
            if (!identifier(e["id"]))
                return QString("The %1 name \"%2\" is not valid. Use letters, digits, '.', '_' or '-', "
                               "starting with a letter or digit, up to 80 characters.")
                    .arg(section.chopped(1), id);
            if (!nodes.contains(text(e["node"])) || !named)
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
Object instanceNode(const Object& component, QString nodeId, Object params) {
    return {{"id", nodeId},
            {"contract", ref(instanceContract)},
            {"algorithm", ref(text(component["id"]), component["version"].toInt())},
            {"params", params},
            {"component", component}};
}
Object contractOf(const Registry& reg, const Object& node) {
    if (!isInstance(node)) {
        auto* step = reg.step(node["contract"].toObject());
        return step ? step->descriptor : Object{};
    }
    auto c = node["component"].toObject();
    if (!componentIssue(c).isEmpty())
        return {};
    auto body = c["graph"].toObject();
    Object inputs, outputs;
    Array optional;
    // A port of an unavailable step keeps its place with a null schema, which matches nothing.
    for (auto v : c["inputs"].toArray()) {
        auto e = v.toObject();
        auto inner = contractOf(reg, findNode(body, text(e["node"])));
        auto schema = inner["inputs"].toObject().value(text(e["port"]));
        inputs[text(e["id"])] = schema.isString() ? schema : QJsonValue();
        if (inner["optional"].toArray().contains(e["port"]))
            optional.append(e["id"]);
    }
    for (auto v : c["outputs"].toArray()) {
        auto e = v.toObject();
        auto schema = outputsOf(contractOf(reg, findNode(body, text(e["node"])))).value(text(e["port"]));
        outputs[text(e["id"])] = schema.isString() ? schema : QJsonValue();
    }
    auto d = ref(instanceContract);
    d["title"] = c["title"];
    d["inputs"] = inputs;
    d["outputs"] = outputs;
    d["optional"] = optional;
    return d;
}
Object algorithmOf(const Registry& reg, const Object& node) {
    if (!isInstance(node)) {
        auto* a = reg.algorithm(reg.step(node["contract"].toObject()), node["algorithm"].toObject());
        return a ? a->descriptor : Object{};
    }
    auto c = node["component"].toObject();
    if (!componentIssue(c).isEmpty())
        return {};
    Object fields;
    for (auto v : c["controls"].toArray()) {
        auto e = v.toObject();
        auto inner = findNode(c["graph"].toObject(), text(e["node"]));
        auto all = algorithmOf(reg, inner)["parameters"].toObject();
        if (!all.contains(text(e["param"])))
            continue; // the step or its parameter is unavailable here
        auto field = all[text(e["param"])].toObject();
        auto saved = inner["params"].toObject();
        if (saved.contains(text(e["param"])) &&
            saved[text(e["param"])].type() == field["default"].type())
            field["default"] = saved[text(e["param"])];
        if (!field.contains("label"))
            field["label"] = e["id"];
        fields[text(e["id"])] = field;
    }
    auto d = ref(text(c["id"]), c["version"].toInt());
    d["title"] = "Component";
    d["parameters"] = fields;
    return d;
}
Object detail::controlled(const Object& component, const Object& inner, const Object& values) {
    auto params = inner["params"].toObject();
    for (auto v : component["controls"].toArray()) {
        auto e = v.toObject();
        if (e["node"] == inner["id"] && values.contains(text(e["id"])))
            params[text(e["param"])] = values[text(e["id"])];
    }
    return params;
}
Object flattened(const Object& g) {
    Array nodes, edges;
    Object scopes;
    QStringList issues;
    QSet<QString> used;
    QHash<QString, Object> definitions;
    QHash<QString, QHash<QString, QString>> scoped; // instance -> body node -> step ID
    for (auto v : g["nodes"].toArray())
        used.insert(text(v.toObject()["id"]));
    for (auto v : g["nodes"].toArray()) {
        const auto n = v.toObject();
        auto id = text(n["id"]);
        if (!isInstance(n)) {
            nodes.append(n);
            continue;
        }
        auto c = n["component"].toObject();
        auto issue = componentIssue(c);
        if (!issue.isEmpty() || definitions.contains(id)) {
            issues << id + ": " + (issue.isEmpty() ? "Duplicate node ID." : issue);
            continue;
        }
        definitions[id] = c;
        auto body = c["graph"].toObject();
        for (auto b : body["nodes"].toArray()) {
            auto inner = b.toObject();
            auto local = text(inner["id"]);
            auto step = id + "." + local;
            if (step.size() > 80)
                step = "c." + QString::fromLatin1(QCryptographicHash::hash((id + "\n" + local).toUtf8(),
                                                                          QCryptographicHash::Sha256)
                                                      .toHex()
                                                      .left(40));
            if (used.contains(step))
                issues << "Node ID " + step + " collides with a step of component " + id + ".";
            used.insert(step);
            scoped[id][local] = step;
            inner["params"] = controlled(c, inner, n["params"].toObject());
            inner["id"] = step;
            nodes.append(inner);
            scopes[step] = Object{{"instance", id}, {"node", local}};
        }
        for (auto b : body["edges"].toArray()) {
            auto e = b.toObject();
            for (auto end : {"from", "to"}) {
                auto p = e[end].toObject();
                auto name = text(p["node"]);
                p["node"] = scoped[id].value(name, id + "." + name);
                e[end] = p;
            }
            edges.append(e);
        }
    }
    auto resolve = [&](Object end, const char* section, QString kind) {
        auto id = text(end["node"]);
        if (!definitions.contains(id))
            return end;
        auto e = entry(definitions.value(id).value(QLatin1String(section)), text(end["port"]));
        if (e.isEmpty()) {
            issues << QString("%1 has no %2 %3.").arg(id, kind, text(end["port"]));
            return Object{};
        }
        return endpoint(scoped[id].value(text(e["node"])), text(e["port"]));
    };
    for (auto v : g["edges"].toArray()) {
        auto e = v.toObject();
        auto from = resolve(e["from"].toObject(), "outputs", "output");
        auto to = resolve(e["to"].toObject(), "inputs", "input");
        if (from.isEmpty() || to.isEmpty())
            continue;
        e["from"] = from;
        e["to"] = to;
        edges.append(e);
    }
    Object flat = g;
    flat["nodes"] = nodes;
    flat["edges"] = edges;
    issues.removeDuplicates();
    return {{"graph", flat}, {"scopes", scopes}, {"issues", Array::fromStringList(issues)}};
}
Object componentCandidates(const Object& g, const Registry& reg, QStringList chosen) {
    QSet<QString> inside(chosen.begin(), chosen.end()), fedInside, fedOutside, usedOutside, used;
    for (auto v : g["edges"].toArray()) {
        auto from = v.toObject()["from"].toObject(), to = v.toObject()["to"].toObject();
        bool source = inside.contains(text(from["node"])), sink = inside.contains(text(to["node"]));
        if (sink)
            (source ? fedInside : fedOutside).insert(target(to, "port"));
        if (source) {
            used.insert(target(from, "port"));
            if (!sink)
                usedOutside.insert(target(from, "port"));
        }
    }
    QList<Array> rows(3); // inputs, outputs, controls
    for (auto v : g["nodes"].toArray()) {
        auto n = v.toObject();
        auto id = text(n["id"]);
        if (!inside.contains(id) || isInstance(n))
            continue;
        auto d = contractOf(reg, n);
        auto inputs = d["inputs"].toObject(), outputs = outputsOf(d);
        for (auto port : inputs.keys())
            if (!fedInside.contains(id + "/" + port))
                rows[0].append(Object{{"node", id},
                                      {"port", port},
                                      {"schema", inputs[port]},
                                      {"required", fedOutside.contains(id + "/" + port)},
                                      {"exposed", true}});
        for (auto port : outputs.keys()) {
            bool required = usedOutside.contains(id + "/" + port);
            rows[1].append(Object{{"node", id},
                                  {"port", port},
                                  {"schema", outputs[port]},
                                  {"required", required},
                                  {"exposed", required || !used.contains(id + "/" + port)}});
        }
        auto names = algorithmOf(reg, n)["parameters"].toObject().keys();
        names.sort();
        for (auto name : names)
            rows[2].append(Object{{"node", id}, {"param", name}, {"exposed", false}});
    }
    // A row is named after its port or parameter, with the node in front when that is not unique.
    for (int section = 0; section < 3; ++section) {
        auto member = section == 2 ? "param" : "port";
        QHash<QString, int> count;
        for (auto v : rows[section])
            ++count[text(v.toObject()[member])];
        for (int i = 0; i < rows[section].size(); ++i) {
            auto row = rows[section][i].toObject();
            auto name = text(row[member]);
            row["id"] = (count[name] > 1 || !identifier(name) ? text(row["node"]) + "." + name : name).left(80);
            rows[section][i] = row;
        }
    }
    return {{"inputs", rows[0]}, {"outputs", rows[1]}, {"controls", rows[2]}};
}
Object makeComponent(const Object& g, const Registry& reg, QStringList chosen, QString id, QString title,
                     const Object& choice) {
    QSet<QString> inside(chosen.begin(), chosen.end());
    Array nodes, edges;
    for (auto v : g["nodes"].toArray())
        if (inside.contains(text(v.toObject()["id"])))
            nodes.append(v);
    for (auto v : g["edges"].toArray())
        if (inside.contains(text(v.toObject()["from"].toObject()["node"])) &&
            inside.contains(text(v.toObject()["to"].toObject()["node"])))
            edges.append(v);
    Object c{{"componentVersion", 1},
             {"id", id},
             {"version", 1},
             {"title", title.trimmed()},
             {"graph", Object{{"schemaVersion", 1}, {"id", "body"}, {"nodes", nodes}, {"edges", edges}}}};
    QSet<QString> open;
    for (QString section : {"inputs", "outputs", "controls"}) {
        auto member = section == "controls" ? "param" : "port";
        Array list;
        for (auto v : choice[section].toArray()) {
            auto row = v.toObject();
            if (row.contains("exposed") && !row["exposed"].toBool())
                continue;
            list.append(Object{{"id", row["id"]}, {"node", row["node"]}, {member, row[member]}});
            if (section == "inputs")
                open.insert(target(row, "port"));
        }
        c[section] = list;
    }
    auto issue = componentIssue(c);
    if (!issue.isEmpty())
        fail(issue);
    // Every input a step needs is either wired inside the component or exposed.
    for (auto v : edges)
        open.insert(target(v.toObject()["to"].toObject(), "port"));
    for (auto v : nodes) {
        auto d = contractOf(reg, v.toObject());
        for (auto port : d["inputs"].toObject().keys())
            if (!open.contains(text(v.toObject()["id"]) + "/" + port) && !d["optional"].toArray().contains(port))
                fail(QString("Expose input %1.%2 or connect it inside the component.")
                         .arg(text(v.toObject()["id"]), port));
    }
    return c;
}
Object collapsed(const Object& g, QStringList chosen, const Object& component, QString instanceId) {
    QSet<QString> inside(chosen.begin(), chosen.end());
    auto issue = componentIssue(component);
    if (!issue.isEmpty())
        fail(issue);
    if (!identifier(instanceId) || (!findNode(g, instanceId).isEmpty() && !inside.contains(instanceId)))
        fail("Choose an unused node ID for the component.");
    auto exposed = [&](const Object& end, const char* section) {
        for (auto v : component[section].toArray())
            if (target(v.toObject(), "port") == target(end, "port"))
                return endpoint(instanceId, text(v.toObject()["id"]));
        fail(QString("%1.%2 is connected outside the component and has to be exposed.")
                 .arg(text(end["node"]), text(end["port"])));
        return Object{};
    };
    Array nodes, edges;
    bool placed = false;
    for (auto v : g["nodes"].toArray()) {
        if (!inside.contains(text(v.toObject()["id"])))
            nodes.append(v);
        else if (!placed)
            nodes.append(instanceNode(component, instanceId));
        placed |= inside.contains(text(v.toObject()["id"]));
    }
    if (!placed)
        fail("Choose the steps the component replaces.");
    for (auto v : g["edges"].toArray()) {
        auto e = v.toObject();
        auto from = e["from"].toObject(), to = e["to"].toObject();
        bool source = inside.contains(text(from["node"])), sink = inside.contains(text(to["node"]));
        if (source && sink)
            continue;
        if (source)
            e["from"] = exposed(from, "outputs");
        if (sink)
            e["to"] = exposed(to, "inputs");
        edges.append(e);
    }
    Object out = g;
    out["nodes"] = nodes;
    out["edges"] = edges;
    return out;
}
Object expanded(const Object& g, QString instanceId, Object* ids) {
    auto instance = findNode(g, instanceId);
    auto c = instance["component"].toObject();
    if (!isInstance(instance) || !componentIssue(c).isEmpty())
        fail(instanceId + " is not a usable component.");
    QSet<QString> used;
    for (auto v : g["nodes"].toArray())
        if (v.toObject()["id"] != instanceId)
            used.insert(text(v.toObject()["id"]));
    Object fresh; // body node -> node ID in the graph
    Array body;
    for (auto v : c["graph"].toObject()["nodes"].toArray()) {
        auto inner = v.toObject();
        auto local = text(inner["id"]), id = local;
        for (int n = 2; used.contains(id); ++n)
            id = local.left(76) + "-" + QString::number(n);
        used.insert(id);
        fresh[local] = id;
        inner["params"] = controlled(c, inner, instance["params"].toObject());
        inner["id"] = id;
        body.append(inner);
    }
    Array nodes, edges;
    for (auto v : g["nodes"].toArray()) {
        if (v.toObject()["id"] != instanceId)
            nodes.append(v);
        else
            for (auto inner : body)
                nodes.append(inner);
    }
    auto moved = [&](const Object& end) {
        return endpoint(fresh.value(text(end["node"])).toString(), text(end["port"]));
    };
    for (auto v : c["graph"].toObject()["edges"].toArray()) {
        auto e = v.toObject();
        e["from"] = moved(e["from"].toObject());
        e["to"] = moved(e["to"].toObject());
        edges.append(e);
    }
    for (auto v : g["edges"].toArray()) {
        auto e = v.toObject();
        bool kept = true;
        for (auto end : {"from", "to"}) {
            auto p = e[end].toObject();
            if (p["node"] != instanceId)
                continue;
            auto inner = entry(c[end == QString("from") ? "outputs" : "inputs"], text(p["port"]));
            kept &= !inner.isEmpty();
            e[end] = moved(inner);
        }
        if (kept)
            edges.append(e);
    }
    if (ids)
        *ids = fresh;
    Object out = g;
    out["nodes"] = nodes;
    out["edges"] = edges;
    return out;
}
Object withComponent(Object project, const Object& component) {
    auto issue = componentIssue(component);
    if (!issue.isEmpty())
        fail(issue);
    auto list = project["components"].toArray();
    for (auto v : list) {
        auto e = v.toObject();
        if (e["id"] != component["id"] || e["version"] != component["version"])
            continue;
        if (e == component)
            return project;
        fail(QString("The project already has a different component %1 version %2.")
                 .arg(text(e["id"]))
                 .arg(e["version"].toInt()));
    }
    list.append(component);
    project["components"] = list;
    return project;
}
Object withoutComponent(Object project, QString id, int version) {
    Array list;
    for (auto v : project["components"].toArray())
        if (v.toObject()["id"] != id || v.toObject()["version"] != version)
            list.append(v);
    project["components"] = list;
    return project;
}
Object withGraph(Object project, const Object& graph) {
    auto issue = structureIssue(graph);
    if (!issue.isEmpty())
        fail(issue);
    auto graphs = project["graphs"].toArray();
    if (graphIds(project).contains(text(graph["id"])))
        fail("The project already has a graph with the ID " + text(graph["id"]) + ".");
    if (graphs.size() >= 64)
        fail("A project holds at most 64 graphs.");
    graphs.append(graph);
    project["graphs"] = graphs;
    return withActiveGraph(project, text(graph["id"]));
}
Object withoutGraph(Object project, QString graphId) {
    auto ids = graphIds(project);
    if (!ids.contains(graphId))
        fail("The project has no graph " + graphId + ".");
    if (ids.size() == 1)
        fail("A project keeps at least one graph.");
    auto active = activeGraph(project);
    auto graphs = project["graphs"].toArray();
    graphs.removeAt(ids.indexOf(graphId));
    ids.removeAll(graphId);
    project["graphs"] = graphs;
    auto state = project["workspace"].toObject(), views = state["graphs"].toObject();
    views.remove(graphId);
    state["graphs"] = views;
    state["active"] = active == graphId ? ids.first() : active;
    project["workspace"] = state;
    return project;
}
QJsonValue viewValue(const Object& project, QString key, QString graphId) {
    if (graphId.isEmpty())
        graphId = activeGraph(project);
    return project["workspace"].toObject()["graphs"].toObject()[graphId].toObject().value(key);
}
Object withViewValue(Object project, QString key, QJsonValue value, QString graphId) {
    if (graphId.isEmpty())
        graphId = activeGraph(project);
    if (!graphIds(project).contains(graphId))
        fail("The project has no graph " + graphId + ".");
    if (QStringList({"positions", "selection", "viewport"}).contains(key) || key.isEmpty())
        fail(key + " belongs to the graph's workspace view.");
    auto state = project["workspace"].toObject(), views = state["graphs"].toObject();
    auto view = views[graphId].toObject();
    if (value.isUndefined())
        view.remove(key);
    else
        view[key] = value;
    views[graphId] = view;
    state["graphs"] = views;
    project["workspace"] = state;
    return project;
}
} // namespace smartflow
