#include "document.h"
#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <cmath>
#include <stdexcept>

namespace smartflow
{
void detail::fail(const QString& s)
{
    throw std::runtime_error(s.toStdString());
}

using detail::fail;

Object ref(QString id, int version)
{
    return {{"id", id}, {"version", version}};
}

Object endpoint(QString node, QString port)
{
    return {{"node", node}, {"port", port}};
}

static QString key(Object r)
{
    return r["id"].toString() + "@" + QString::number(r["version"].toInt());
}

void Registry::add(Step s)
{
    auto k = key(s.descriptor);
    if (entries.contains(k))
        fail("Duplicate contract " + k);
    if (s.descriptor["id"] == "smartflow.component")
        fail("The contract ID smartflow.component is reserved for component instances.");
    entries.insert(k, std::move(s));
}

const Step* Registry::step(Object r) const
{
    auto it = entries.constFind(key(r));
    return it == entries.cend() ? nullptr : &it.value();
}

const Implementation* Registry::algorithm(const Step* s, Object r) const
{
    if (s)
        for (auto& a : s->algorithms)
            if (key(a.descriptor) == key(r))
                return &a;
    return nullptr;
}

Object defaults(const Object& algorithm)
{
    Object d, fields = algorithm["parameters"].toObject();
    for (auto i = fields.begin(); i != fields.end(); ++i)
        d[i.key()] = i.value().toObject()["default"];
    return d;
}

Object findNode(const Object& graph, QString id)
{
    for (auto v : graph["nodes"].toArray())
        if (v.toObject()["id"] == id)
            return v.toObject();
    return {};
}

bool detail::identifier(const QJsonValue& v)
{
    static QRegularExpression pattern("^[a-zA-Z0-9][a-zA-Z0-9_.-]{0,79}$");
    return v.isString() && pattern.match(v.toString()).hasMatch();
}

using detail::identifier;

static bool versioned(Object r)
{
    return identifier(r["id"]) && r["version"].toInteger() > 0;
}

static bool boundedJson(QJsonValue v, int depth = 0)
{
    if (depth > 8)
        return false;
    if (v.isObject())
    {
        auto obj = v.toObject();
        if (obj.size() > 64)
            return false;
        for (auto val : obj)
            if (!boundedJson(val, depth + 1))
                return false;
    }
    if (v.isArray())
    {
        auto arr = v.toArray();
        if (arr.size() > 64)
            return false;
        for (auto val : arr)
            if (!boundedJson(val, depth + 1))
                return false;
    }
    return true;
}

QString structureIssue(const Object& g)
{
    if (g["schemaVersion"] != 1 || !identifier(g["id"]))
        return "Expected a version-1 graph with a valid ID.";
    auto ns = g["nodes"].toArray(), es = g["edges"].toArray();
    if (ns.isEmpty() || ns.size() > 64 || !g["edges"].isArray() || es.size() > 256)
        return "A graph needs 1–64 nodes and at most 256 edges.";
    for (auto v : ns)
    {
        auto n = v.toObject();
        if (!identifier(n["id"]) || !versioned(n["contract"].toObject()) || !versioned(n["algorithm"].toObject()) ||
            !n["params"].isObject() || !boundedJson(n["params"]))
            return "Invalid node identity, version or parameters.";
    }
    for (auto v : es)
        for (auto k : {"from", "to"})
        {
            auto e = v.toObject()[k].toObject();
            if (!identifier(e["node"]) || !identifier(e["port"]))
                return "Invalid connection endpoint.";
        }
    return {};
}

Object workspaceFor(Object graph)
{
    QString issue = structureIssue(graph);
    if (!issue.isEmpty())
        fail(issue);
    Object positions;
    int i = 0;
    for (auto v : graph["nodes"].toArray())
    {
        positions[v.toObject()["id"].toString()] = Object{{"x", 16 + (i % 4) * 226}, {"y", 20 + (i / 4) * 250}};
        ++i;
    }
    return {{"workspaceVersion", 1},
            {"graph", graph},
            {"positions", positions},
            {"selection", graph["nodes"].toArray().first().toObject()["id"]},
            {"viewport", Object{{"x", 8}, {"y", 12}, {"scale", .75}}},
            {"panels", Array{"graph", "viewer", "gantt", "inspector"}},
            {"column", 56},
            {"row", 63}};
}

Object readWorkspace(Object w, bool imported)
{
    if (!w.contains("workspaceVersion"))
        return workspaceFor(w);
    if (w["workspaceVersion"] != 1)
        fail("Unsupported workspace version.");
    auto out = workspaceFor(w["graph"].toObject()), pos = out["positions"].toObject();
    auto coordinate = [imported](QJsonValue v, int limit)
    {
        double x = v.toDouble();
        return imported ? qBound(-double(limit), x, double(limit)) : x;
    };
    for (auto i = pos.begin(); i != pos.end(); ++i)
    {
        auto p = w["positions"].toObject()[i.key()].toObject();
        if (p["x"].isDouble() && p["y"].isDouble())
            i.value() = Object{{"x", coordinate(p["x"], 10000)}, {"y", coordinate(p["y"], 10000)}};
    }
    out["positions"] = pos;
    auto view = w["viewport"].toObject();
    if (view["x"].isDouble() && view["y"].isDouble() && view["scale"].isDouble())
        out["viewport"] = Object{{"x", coordinate(view["x"], 20000)},
                                 {"y", coordinate(view["y"], 20000)},
                                 {"scale", qBound(.25, view["scale"].toDouble(), 2.)}};
    auto panels = w["panels"].toArray();
    QSet<QString> seen;
    QStringList allowed = {"graph", "viewer", "gantt", "inspector", "results"};
    for (auto p : panels)
        if (allowed.contains(p.toString()))
            seen.insert(p.toString());
    if (!panels.isEmpty() && seen.size() == panels.size())
        out["panels"] = panels;
    panels = out["panels"].toArray();
    if (w["layout"] == "results" && !panels.contains("results"))
    {
        panels.append("results");
        out["panels"] = panels;
    }
    if (w["column"].isDouble())
        out["column"] = qBound(27., w["column"].toDouble(), 73.);
    if (w["row"].isDouble())
        out["row"] = qBound(30., w["row"].toDouble(), 75.);
    if (w["selection"].isNull() || pos.contains(w["selection"].toString()))
        out["selection"] = w["selection"];
    return out;
}

Object readFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        fail(file.errorString());
    if (file.size() > 16 * 1024 * 1024) // a project holds up to 64 graphs
        fail("Choose a JSON file under 16 MB.");
    QJsonParseError err;
    auto doc = QJsonDocument::fromJson(file.readAll(), &err);
    if (!doc.isObject())
        fail("Unreadable JSON document: " + err.errorString());
    return doc.object();
}

void writeFile(const QString& path, const Object& data)
{
    QSaveFile file(path);
    auto bytes = QJsonDocument(data).toJson();
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        fail(file.errorString());
}
} // namespace smartflow
