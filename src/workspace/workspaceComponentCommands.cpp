#include "workspaceComponentCommands.h"
#include "workspaceHelpers.h"
#include "workspaceState.h"
#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <smartflow/validation.h>
#include <smartflow/project.h>
#include <stdexcept>
#include <utility>

namespace smartflow
{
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
        for (const QJsonValue& nodeValue : graph["nodes"].toArray())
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
    for (const QJsonValue& componentValue : workspaceState.projectState.project().value("components").toArray())
        if (componentIssue(componentValue.toObject()).isEmpty())
            valid << componentValue.toObject();
    return valid;
}

// The newest library definition whose version is greater than the instance's.
Object WorkspaceComponentCommands::libraryUpdate(const Object& node) const
{
    if (!isInstance(node))
        return {};
    const auto held{node["component"].toObject()};
    const auto algorithm{node["algorithm"].toObject()};
    const QJsonValue id{held.contains("id") ? held.value("id") : algorithm.value("id")};
    qint64 newestVersion{held.value("version").toInteger(algorithm.value("version").toInteger())};
    Object latest;
    for (const Object& component : components())
    {
        const qint64 version{component["version"].toInteger()};
        if (component["id"] == id && version > newestVersion)
        {
            latest = component;
            newestVersion = version;
        }
    }
    return latest;
}

bool WorkspaceComponentCommands::addComponent(Object component)
{
    try
    {
        workspaceState.editing.setProject(withComponent(workspaceState.projectState.project(), component));
        return true;
    }
    catch (const std::exception& e)
    {
        return workspaceState.refuse(QString::fromUtf8(e.what()));
    }
}

bool WorkspaceComponentCommands::removeComponent(QString id, qint64 version)
{
    const Object& project{workspaceState.projectState.project()};
    Object next{withoutComponentVersion(project, id, version)};
    if (next.value("components").toArray() == project.value("components").toArray())
        return workspaceState.refuse(QString("The library has no component %1 version %2.").arg(id).arg(version));
    workspaceState.editing.setProject(next);
    return true;
}

QString WorkspaceComponentCommands::createComponent(QStringList nodes, QString title, Object choice, QString* refusal)
{
    const Object graph{workspaceState.activeGraph()};
    const QString ambiguity{ambiguousNodeIssue(graph, nodes)};
    if (!ambiguity.isEmpty())
    {
        workspaceState.refuse(ambiguity, refusal);
        return {};
    }
    try
    {
        if (title.trimmed().isEmpty())
            throw std::runtime_error("Enter a title for the component.");
        if (nodes.isEmpty())
            throw std::runtime_error("Choose the steps the component replaces.");
        QStringList stored;
        for (const QJsonValue& value : workspaceState.projectState.project().value("components").toArray())
            stored << value.toObject()["id"].toString();
        QString base{slug(title, "component")};
        QString id{unusedId(base, [&](const QString& candidate) { return stored.contains(candidate); })};
        const Object component{makeComponent(graph, workspaceState.registry, nodes, id, title, choice)};
        QString nodeId{unusedId(base, nodeTaken(graph))};
        const Object packed{collapsed(graph, nodes, component, nodeId)};
        // The instance stands where the first of the replaced steps stood.
        auto positions{workspaceState.projectState.workspace().value("positions").toObject()};
        QJsonValue first(QJsonValue::Undefined);
        for (const QJsonValue& value : graph["nodes"].toArray())
        {
            auto replaced{value.toObject()["id"].toString()};
            if (!nodes.contains(replaced))
                continue;
            if (first.isUndefined())
                first = positions.value(replaced);
            positions.remove(replaced);
        }
        positions[nodeId] = first.isObject() ? first : QJsonValue(spot({16, 20}));
        Object next{workspaceState.projectState.workspace()};
        next["graph"] = packed;
        next["positions"] = positions;
        next["selection"] = nodeId;
        Object updated{withComponent(workspaceState.projectState.project(), component)};
        return workspaceState.editing.apply(std::move(next), true, std::move(updated), refusal) ? nodeId : QString();
    }
    catch (const std::exception& e)
    {
        workspaceState.refuse(QString::fromUtf8(e.what()), refusal);
        return {};
    }
}

QStringList WorkspaceComponentCommands::insertComponent(Object definition, bool asInstance)
{
    const Object graph{workspaceState.activeGraph()};
    const Object& component{definition};
    try
    {
        QString issue{componentIssue(component)};
        if (!issue.isEmpty())
            throw std::runtime_error(issue.toStdString());
        QString nodeId{unusedId(component["id"].toString().left(60), nodeTaken(graph))};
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
            for (const QJsonValue& value : component["graph"].toObject()["nodes"].toArray())
                added << ids[value.toObject()["id"].toString()].toString();
        }
        // The new cards go below the selected step, side by side.
        auto positions{workspaceState.projectState.workspace().value("positions").toObject()};
        const QString selection{workspaceState.projectState.workspace().value("selection").toString()};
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
    const Object graph{workspaceState.activeGraph()};
    const QString ambiguity{ambiguousNodeIssue(graph, {nodeId})};
    if (!ambiguity.isEmpty())
        return workspaceState.refuse(ambiguity);
    try
    {
        Object ids;
        const Object next{expanded(graph, nodeId, &ids)};
        // The first step takes the place of the instance and the others follow to its right.
        auto positions{workspaceState.projectState.workspace().value("positions").toObject()};
        QPointF origin{placed(positions, nodeId)};
        positions.remove(nodeId);
        QStringList steps;
        for (const QJsonValue& value :
             findNode(graph, nodeId)["component"].toObject()["graph"].toObject()["nodes"].toArray())
            steps << ids[value.toObject()["id"].toString()].toString();
        for (int i{0}; i < steps.size(); ++i)
            positions[steps[i]] = spot(freeSpot(positions, origin + QPointF(226 * i, 0)));
        auto selected{workspaceState.projectState.workspace().value("selection").toString()};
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
    const Object graph{workspaceState.activeGraph()};
    const QString ambiguity{ambiguousNodeIssue(graph, {nodeId})};
    if (!ambiguity.isEmpty())
        return workspaceState.refuse(ambiguity);
    const Object node{findNode(graph, nodeId)};
    const Object latest{libraryUpdate(node)};
    if (latest.isEmpty())
        return workspaceState.refuse("The library has no newer version of this component.");
    Object next{node};
    auto algorithm{node["algorithm"].toObject()};
    algorithm["version"] = latest["version"];
    next["algorithm"] = algorithm;
    next["component"] = latest;
    Object values;
    const auto saved{node["params"].toObject()};
    for (const QJsonValue& value : latest["controls"].toArray())
    {
        auto control{value.toObject()["id"].toString()};
        if (saved.contains(control))
            values[control] = saved[control];
    }
    next["params"] = values;
    const Object before{stepTypeOf(workspaceState.registry, node)};
    const Object after{stepTypeOf(workspaceState.registry, next)};
    for (const QJsonValue& value : graph["edges"].toArray())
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
                        .arg(latest["version"].toInteger())
                        .arg(QString(output ? "output" : "input"), port));
        }
    auto nodes{graph["nodes"].toArray()};
    for (int i{0}; i < nodes.size(); ++i)
        if (nodes[i].toObject()["id"] == nodeId)
            nodes[i] = next;
    Object changed{graph};
    changed["nodes"] = nodes;
    return workspaceState.editing.editGraph(changed,
                                            workspaceState.projectState.workspace().value("positions").toObject(),
                                            workspaceState.projectState.workspace().value("selection").toString());
}

// The steps of a component as one more graph of the project, to change them and package them again.
bool WorkspaceComponentCommands::editCopy(Object definition)
{
    const Object& component{definition};
    QString issue{componentIssue(component)};
    if (!issue.isEmpty())
        return workspaceState.refuse(issue);
    QStringList ids{graphIds(workspaceState.projectState.project())};
    Object body{component["graph"].toObject()};
    body["id"] = unusedId(component["id"].toString().left(60),
                          [&](const QString& candidate) { return ids.contains(candidate); });
    return workspaceState.editing.addGraph(body);
}
} // namespace smartflow
