#include "workspaceComponentCommands.h"
#include "workspaceState.h"
#include <smartflow/workflowComponent.h>
#include <smartflow/graph.h>
#include <smartflow/workflowProject.h>
#include <stdexcept>

namespace smartflow
{
QPointF freeSpot(const Object& positions, QPointF wanted, int count)
{
    auto taken{
        [&](QPointF at)
        {
            for (auto positionValue : positions)
            {
                const auto position{positionValue.toObject()};
                if (qAbs(position["x"].toDouble() - at.x()) < 198 && qAbs(position["y"].toDouble() - at.y()) < 140)
                    return true;
            }
            return false;
        }};
    for (;;)
    {
        bool occupied{false};
        for (int i{0}; i < count && !occupied; ++i)
            occupied = taken(wanted + QPointF(226 * i, 0));
        if (!occupied)
            return wanted;
        wanted.ry() += 156;
    }
}

QString slug(QString text, QString fallback)
{
    QString out;
    for (auto character : text.trimmed().toLower())
    {
        bool plain{(character >= 'a' && character <= 'z') || (character >= '0' && character <= '9') ||
                   character == '_' || character == '.'};
        if (plain)
            out += character;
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
    auto id{base};
    for (int i{2}; used(id); ++i)
        id = base + "-" + QString::number(i);
    return id;
}

static Object spot(QPointF position)
{
    return {{"x", position.x()}, {"y", position.y()}};
}

static QPointF placed(const Object& positions, const QString& id)
{
    const auto position{positions[id].toObject()};
    return {position["x"].toDouble(16), position["y"].toDouble(20)};
}

// Whether a node of the graph has this ID or one that a step of an instance with this ID would take.
static std::function<bool(const QString&)> nodeTaken(const Object& graph)
{
    return [graph](const QString& id)
    {
        for (auto nodeValue : graph["nodes"].toArray())
        {
            auto other{nodeValue.toObject()["id"].toString()};
            if (other == id || other.startsWith(id + "."))
                return true;
        }
        return false;
    };
}

WorkspaceComponentCommands::WorkspaceComponentCommands(WorkspaceState& workspaceState) : workspaceState(workspaceState)
{
}

QList<Object> WorkspaceComponentCommands::components() const
{
    QList<Object> valid;
    for (auto componentValue : workspaceState.projectState.project.value("components").toArray())
        if (componentIssue(componentValue.toObject()).isEmpty())
            valid << componentValue.toObject();
    return valid;
}

// The newest library definition with the ID of an instance's component, unless the instance holds it.
Object WorkspaceComponentCommands::libraryUpdate(const Object& node) const
{
    if (!isInstance(node))
        return {};
    const auto held{node["component"].toObject()};
    const auto id{held.contains("id") ? held.value("id") : node["algorithm"].toObject().value("id")};
    Object latest;
    for (const auto& component : components())
        if (component["id"] == id && (latest.isEmpty() || component["version"].toInt() > latest["version"].toInt()))
            latest = component;
    return latest == held ? Object{} : latest;
}

bool WorkspaceComponentCommands::addComponent(Object component)
{
    try
    {
        workspaceState.editing.setProject(withComponent(workspaceState.projectState.project, component));
        return true;
    }
    catch (const std::exception& e)
    {
        return workspaceState.refuse(QString::fromUtf8(e.what()));
    }
}

bool WorkspaceComponentCommands::removeComponent(QString id, int version)
{
    bool held{false};
    for (auto value : workspaceState.projectState.project.value("components").toArray())
        held |= value.toObject()["id"] == id && value.toObject()["version"] == version;
    if (!held)
        return workspaceState.refuse(QString("The library has no component %1 version %2.").arg(id).arg(version));
    workspaceState.editing.setProject(withoutComponent(workspaceState.projectState.project, id, version));
    return true;
}

QString WorkspaceComponentCommands::createComponent(QStringList nodes, QString title, Object choice)
{
    const auto graph{workspaceState.ui->graph()};
    try
    {
        if (title.trimmed().isEmpty())
            throw std::runtime_error("Enter a title for the component.");
        if (nodes.isEmpty())
            throw std::runtime_error("Choose the steps the component replaces.");
        QStringList stored;
        for (auto value : workspaceState.projectState.project.value("components").toArray())
            stored << value.toObject()["id"].toString();
        auto base{slug(title, "component")};
        auto id{unusedId(base, [&](const QString& candidate) { return stored.contains(candidate); })};
        const auto component{makeComponent(graph, workspaceState.registry, nodes, id, title, choice)};
        auto nodeId{unusedId(base, nodeTaken(graph))};
        const auto packed{collapsed(graph, nodes, component, nodeId)};
        // The instance stands where the first of the replaced steps stood.
        auto positions{workspaceState.projectState.activeWorkspace.value("positions").toObject()};
        QJsonValue first(QJsonValue::Undefined);
        for (auto value : graph["nodes"].toArray())
        {
            auto replaced{value.toObject()["id"].toString()};
            if (!nodes.contains(replaced))
                continue;
            if (first.isUndefined())
                first = positions.value(replaced);
            positions.remove(replaced);
        }
        positions[nodeId] = first.isObject() ? first : QJsonValue(spot({16, 20}));
        auto next{workspaceState.projectState.activeWorkspace};
        next["graph"] = packed;
        next["positions"] = positions;
        next["selection"] = nodeId;
        return workspaceState.editing.apply(next, true, withComponent(workspaceState.projectState.project, component))
                   ? nodeId
                   : QString();
    }
    catch (const std::exception& e)
    {
        workspaceState.refuse(QString::fromUtf8(e.what()));
        return {};
    }
}

QStringList WorkspaceComponentCommands::insertComponent(Object definition, bool asInstance)
{
    const auto graph{workspaceState.ui->graph()};
    const Object& component{definition};
    try
    {
        auto issue{componentIssue(component)};
        if (!issue.isEmpty())
            throw std::runtime_error(issue.toStdString());
        auto nodeId{unusedId(component["id"].toString().left(60), nodeTaken(graph))};
        auto nodes{graph["nodes"].toArray()};
        nodes.append(instanceNode(component, nodeId));
        Object next{graph};
        next["nodes"] = nodes;
        QStringList added{nodeId};
        if (!asInstance)
        {
            Object ids;
            next = expanded(next, nodeId, &ids);
            added.clear();
            for (auto value : component["graph"].toObject()["nodes"].toArray())
                added << ids[value.toObject()["id"].toString()].toString();
        }
        // The new cards go below the selected step, side by side.
        auto positions{workspaceState.projectState.activeWorkspace.value("positions").toObject()};
        const QString selection{workspaceState.projectState.activeWorkspace.value("selection").toString()};
        QPointF at{freeSpot(positions, placed(positions, selection) + QPointF(0, 156), int(added.size()))};
        for (int i{0}; i < added.size(); ++i)
            positions[added[i]] = spot(at + QPointF(226 * i, 0));
        return workspaceState.editing.editGraph(next, positions, added.first()) ? added : QStringList();
    }
    catch (const std::exception& e)
    {
        workspaceState.refuse(QString::fromUtf8(e.what()));
        return {};
    }
}

bool WorkspaceComponentCommands::expandInstance(QString nodeId)
{
    const auto graph{workspaceState.ui->graph()};
    try
    {
        Object ids;
        const auto next{expanded(graph, nodeId, &ids)};
        // The first step takes the place of the instance and the others follow to its right.
        auto positions{workspaceState.projectState.activeWorkspace.value("positions").toObject()};
        auto origin{placed(positions, nodeId)};
        positions.remove(nodeId);
        QStringList steps;
        for (auto value : findNode(graph, nodeId)["component"].toObject()["graph"].toObject()["nodes"].toArray())
            steps << ids[value.toObject()["id"].toString()].toString();
        for (int i{0}; i < steps.size(); ++i)
            positions[steps[i]] = spot(freeSpot(positions, origin + QPointF(226 * i, 0)));
        auto selected{workspaceState.projectState.activeWorkspace.value("selection").toString()};
        return workspaceState.editing.editGraph(next, positions, selected == nodeId ? steps.value(0) : selected);
    }
    catch (const std::exception& e)
    {
        return workspaceState.refuse(QString::fromUtf8(e.what()));
    }
}

// Replaces the definition an instance holds by the library's. What is wired to the instance has to fit
// the new definition as it fitted the old one.
bool WorkspaceComponentCommands::updateInstance(QString nodeId)
{
    const auto graph{workspaceState.ui->graph()};
    const auto node{findNode(graph, nodeId)};
    const auto latest{libraryUpdate(node)};
    if (latest.isEmpty())
        return workspaceState.refuse("The library holds no other definition of this component.");
    auto next{node};
    auto algorithm{node["algorithm"].toObject()};
    algorithm["version"] = latest["version"];
    next["algorithm"] = algorithm;
    next["component"] = latest;
    Object values;
    const auto saved{node["params"].toObject()};
    for (auto value : latest["controls"].toArray())
    {
        auto control{value.toObject()["id"].toString()};
        if (saved.contains(control))
            values[control] = saved[control];
    }
    next["params"] = values;
    const Object before{contractOf(workspaceState.registry, node)};
    const Object after{contractOf(workspaceState.registry, next)};
    for (auto value : graph["edges"].toArray())
        for (bool output : {true, false})
        {
            const auto end{value.toObject()[output ? "from" : "to"].toObject()};
            if (end["node"] != nodeId)
                continue;
            auto port{end["port"].toString()};
            const Object was{output ? outputsOf(before) : before["inputs"].toObject()};
            const Object now{output ? outputsOf(after) : after["inputs"].toObject()};
            if (!now.contains(port) || (was.contains(port) && was[port] != now[port]))
                return workspaceState.refuse(
                    QString("The library's %1 version %2 has no matching %3 %4, which is connected "
                            "here. Disconnect it first.")
                        .arg(latest["id"].toString())
                        .arg(latest["version"].toInt())
                        .arg(QString(output ? "output" : "input"), port));
        }
    auto nodes{graph["nodes"].toArray()};
    for (int i{0}; i < nodes.size(); ++i)
        if (nodes[i].toObject()["id"] == nodeId)
            nodes[i] = next;
    Object changed{graph};
    changed["nodes"] = nodes;
    return workspaceState.editing.editGraph(changed,
                                            workspaceState.projectState.activeWorkspace.value("positions").toObject(),
                                            workspaceState.projectState.activeWorkspace.value("selection").toString());
}

// The steps of a component as one more graph of the project, to change them and package them again.
bool WorkspaceComponentCommands::editCopy(Object definition)
{
    const Object& component{definition};
    auto issue{componentIssue(component)};
    if (!issue.isEmpty())
        return workspaceState.refuse(issue);
    auto ids{graphIds(workspaceState.projectState.project)};
    Object body{component["graph"].toObject()};
    body["id"] = unusedId(component["id"].toString().left(60),
                          [&](const QString& candidate) { return ids.contains(candidate); });
    return workspaceState.editing.addGraph(body);
}
} // namespace smartflow
