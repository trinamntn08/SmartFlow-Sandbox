#include "editorComponents.h"
#include <stdexcept>

namespace smartflow
{
QPointF freeSpot(const Object& positions, QPointF wanted, int count)
{
    auto taken = [&](QPointF at)
    {
        for (auto v : positions)
        {
            const auto q = v.toObject();
            if (qAbs(q["x"].toDouble() - at.x()) < 198 && qAbs(q["y"].toDouble() - at.y()) < 140)
                return true;
        }
        return false;
    };
    for (;;)
    {
        bool occupied = false;
        for (int i = 0; i < count && !occupied; ++i)
            occupied = taken(wanted + QPointF(226 * i, 0));
        if (!occupied)
            return wanted;
        wanted.ry() += 156;
    }
}

QString slug(QString text, QString fallback)
{
    QString out;
    for (auto c : text.trimmed().toLower())
    {
        bool plain = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.';
        if (plain)
            out += c;
        else if (!out.isEmpty() && !out.endsWith('-'))
            out += '-'; // one dash for a run of other characters
    }
    while (!out.isEmpty() && !out[0].isLetterOrNumber())
        out.remove(0, 1);
    out = out.left(60); // leaves room for a suffix within the 80 characters of an ID
    while (out.endsWith('-'))
        out.chop(1);
    return out.isEmpty() ? fallback : out;
}

QString unusedId(QString base, const std::function<bool(const QString&)>& used)
{
    auto id = base;
    for (int i = 2; used(id); ++i)
        id = base + "-" + QString::number(i);
    return id;
}

static Object spot(QPointF p)
{
    return {{"x", p.x()}, {"y", p.y()}};
}

static QPointF placed(const Object& positions, const QString& id)
{
    const auto p = positions[id].toObject();
    return {p["x"].toDouble(16), p["y"].toDouble(20)};
}

// Whether a node of the graph has this ID or one that a step of an instance with this ID would take.
static std::function<bool(const QString&)> nodeTaken(const Object& graph)
{
    return [graph](const QString& id)
    {
        for (auto v : graph["nodes"].toArray())
        {
            auto other = v.toObject()["id"].toString();
            if (other == id || other.startsWith(id + "."))
                return true;
        }
        return false;
    };
}

QList<Object> Editor::State::components() const
{
    QList<Object> valid;
    for (auto v : project.value("components").toArray())
        if (componentIssue(v.toObject()).isEmpty())
            valid << v.toObject();
    return valid;
}

// The newest library definition with the ID of an instance's component, unless the instance holds it.
Object Editor::State::libraryUpdate(const Object& node) const
{
    if (!isInstance(node))
        return {};
    const auto held = node["component"].toObject();
    const auto id = held.contains("id") ? held.value("id") : node["algorithm"].toObject().value("id");
    Object latest;
    for (const auto& c : components())
        if (c["id"] == id && (latest.isEmpty() || c["version"].toInt() > latest["version"].toInt()))
            latest = c;
    return latest == held ? Object{} : latest;
}

bool Editor::State::addComponent(Object component)
{
    try
    {
        setProject(withComponent(project, component));
        return true;
    }
    catch (const std::exception& e)
    {
        return refuse(QString::fromUtf8(e.what()));
    }
}

bool Editor::State::removeComponent(QString id, int version)
{
    bool held = false;
    for (auto v : project.value("components").toArray())
        held |= v.toObject()["id"] == id && v.toObject()["version"] == version;
    if (!held)
        return refuse(QString("The library has no component %1 version %2.").arg(id).arg(version));
    setProject(withoutComponent(project, id, version));
    return true;
}

QString Editor::State::createComponent(QStringList nodes, QString title, Object choice)
{
    const auto graph = ui->graph();
    try
    {
        if (title.trimmed().isEmpty())
            throw std::runtime_error("Enter a title for the component.");
        if (nodes.isEmpty())
            throw std::runtime_error("Choose the steps the component replaces.");
        QStringList stored;
        for (auto v : project.value("components").toArray())
            stored << v.toObject()["id"].toString();
        auto base = slug(title, "component");
        auto id = unusedId(base, [&](const QString& s) { return stored.contains(s); });
        const auto component = makeComponent(graph, options.registry, nodes, id, title, choice);
        auto nodeId = unusedId(base, nodeTaken(graph));
        const auto packed = collapsed(graph, nodes, component, nodeId);
        // The instance stands where the first of the replaced steps stood.
        auto positions = doc.value("positions").toObject();
        QJsonValue first(QJsonValue::Undefined);
        for (auto v : graph["nodes"].toArray())
        {
            auto replaced = v.toObject()["id"].toString();
            if (!nodes.contains(replaced))
                continue;
            if (first.isUndefined())
                first = positions.value(replaced);
            positions.remove(replaced);
        }
        positions[nodeId] = first.isObject() ? first : QJsonValue(spot({16, 20}));
        auto next = doc;
        next["graph"] = packed;
        next["positions"] = positions;
        next["selection"] = nodeId;
        return apply(next, true, withComponent(project, component)) ? nodeId : QString();
    }
    catch (const std::exception& e)
    {
        refuse(QString::fromUtf8(e.what()));
        return {};
    }
}

QStringList Editor::State::insertComponent(Object definition, bool asInstance)
{
    const auto graph = ui->graph();
    const Object& component = definition;
    try
    {
        auto issue = componentIssue(component);
        if (!issue.isEmpty())
            throw std::runtime_error(issue.toStdString());
        auto nodeId = unusedId(component["id"].toString().left(60), nodeTaken(graph));
        auto nodes = graph["nodes"].toArray();
        nodes.append(instanceNode(component, nodeId));
        Object next = graph;
        next["nodes"] = nodes;
        QStringList added{nodeId};
        if (!asInstance)
        {
            Object ids;
            next = expanded(next, nodeId, &ids);
            added.clear();
            for (auto v : component["graph"].toObject()["nodes"].toArray())
                added << ids[v.toObject()["id"].toString()].toString();
        }
        // The new cards go below the selected step, side by side.
        auto positions = doc.value("positions").toObject();
        auto at = freeSpot(positions, placed(positions, doc.value("selection").toString()) + QPointF(0, 156),
                           int(added.size()));
        for (int i = 0; i < added.size(); ++i)
            positions[added[i]] = spot(at + QPointF(226 * i, 0));
        return editGraph(next, positions, added.first()) ? added : QStringList();
    }
    catch (const std::exception& e)
    {
        refuse(QString::fromUtf8(e.what()));
        return {};
    }
}

bool Editor::State::expandInstance(QString nodeId)
{
    const auto graph = ui->graph();
    try
    {
        Object ids;
        const auto next = expanded(graph, nodeId, &ids);
        // The first step takes the place of the instance and the others follow to its right.
        auto positions = doc.value("positions").toObject();
        auto origin = placed(positions, nodeId);
        positions.remove(nodeId);
        QStringList steps;
        for (auto v : findNode(graph, nodeId)["component"].toObject()["graph"].toObject()["nodes"].toArray())
            steps << ids[v.toObject()["id"].toString()].toString();
        for (int i = 0; i < steps.size(); ++i)
            positions[steps[i]] = spot(freeSpot(positions, origin + QPointF(226 * i, 0)));
        auto selected = doc.value("selection").toString();
        return editGraph(next, positions, selected == nodeId ? steps.value(0) : selected);
    }
    catch (const std::exception& e)
    {
        return refuse(QString::fromUtf8(e.what()));
    }
}

// Replaces the definition an instance holds by the library's. What is wired to the instance has to fit
// the new definition as it fitted the old one.
bool Editor::State::updateInstance(QString nodeId)
{
    const auto graph = ui->graph();
    const auto node = findNode(graph, nodeId);
    const auto latest = libraryUpdate(node);
    if (latest.isEmpty())
        return refuse("The library holds no other definition of this component.");
    auto next = node;
    auto algorithm = node["algorithm"].toObject();
    algorithm["version"] = latest["version"];
    next["algorithm"] = algorithm;
    next["component"] = latest;
    Object values;
    const auto saved = node["params"].toObject();
    for (auto v : latest["controls"].toArray())
    {
        auto control = v.toObject()["id"].toString();
        if (saved.contains(control))
            values[control] = saved[control];
    }
    next["params"] = values;
    const Object before = contractOf(options.registry, node), after = contractOf(options.registry, next);
    for (auto v : graph["edges"].toArray())
        for (bool output : {true, false})
        {
            const auto end = v.toObject()[output ? "from" : "to"].toObject();
            if (end["node"] != nodeId)
                continue;
            auto port = end["port"].toString();
            const Object was = output ? outputsOf(before) : before["inputs"].toObject(),
                         now = output ? outputsOf(after) : after["inputs"].toObject();
            if (!now.contains(port) || (was.contains(port) && was[port] != now[port]))
                return refuse(QString("The library's %1 version %2 has no matching %3 %4, which is connected "
                                      "here. Disconnect it first.")
                                  .arg(latest["id"].toString())
                                  .arg(latest["version"].toInt())
                                  .arg(QString(output ? "output" : "input"), port));
        }
    auto nodes = graph["nodes"].toArray();
    for (int i = 0; i < nodes.size(); ++i)
        if (nodes[i].toObject()["id"] == nodeId)
            nodes[i] = next;
    Object changed = graph;
    changed["nodes"] = nodes;
    return editGraph(changed, doc.value("positions").toObject(), doc.value("selection").toString());
}

// The steps of a component as one more graph of the project, to change them and package them again.
bool Editor::State::editCopy(Object definition)
{
    const Object& component = definition;
    auto issue = componentIssue(component);
    if (!issue.isEmpty())
        return refuse(issue);
    auto ids = graphIds(project);
    Object body = component["graph"].toObject();
    body["id"] = unusedId(component["id"].toString().left(60), [&](const QString& s) { return ids.contains(s); });
    return addGraph(body);
}
} // namespace smartflow
