#include "componentDefinition.h"
#include "component.h"
#include "graphData.h"
#include "internal.h"
#include <QSet>

namespace smartflow::detail
{
bool isSupportedInstance(const Object& node)
{
    return isInstance(node) && node["stepType"].toObject()["version"] == 1;
}

QString missingComponentIssue(const Object& node)
{
    if (!isSupportedInstance(node))
        return "missing step type " + referenceKey(node["stepType"].toObject());
    return "missing component " + referenceKey(node["algorithm"].toObject());
}

QString oldComponentGraphIssue(const Object& definition)
{
    const auto body{definition["graph"].toObject()};
    if (definition["componentVersion"] == 1 && body["schemaVersion"] == 1)
        return GraphView::shapeIssue(body);
    return {};
}

QString target(const Object& entry, const QString& member)
{
    return entry["node"].toString() + "/" + entry[member].toString();
}

QString target(const PortEndpoint& endpoint)
{
    return endpoint.node.value + "/" + endpoint.port;
}

static QString componentBodyIssue(const Object& definition, const GraphView& body)
{
    const QString issue{body.structureIssue()};
    if (!issue.isEmpty())
        return issue;
    for (const NodeView& node : body.nodes())
        if (node.stepType().id == componentStepTypeId)
            return "A component cannot contain another component.";
    QSet<QString> fed;
    for (const GraphEdge& edge : body.edges())
        fed.insert(target(edge.to));
    for (const InterfaceSection& section : interfaceSections)
    {
        if ((definition.contains(section.name) && !definition[section.name].isArray()) ||
            definition[section.name].toArray().size() > 256)
            return "Invalid component interface.";
        QSet<QString> ids;
        QSet<QString> targets;
        for (auto itemValue : definition[section.name].toArray())
        {
            auto entryObject{itemValue.toObject()};
            QString id{entryObject["id"].toString()};
            QString where{target(entryObject, section.member)};
            bool named{section.name == "controls" ? !entryObject[section.member].toString().isEmpty()
                                                  : identifier(entryObject[section.member])};
            if (!identifier(entryObject["id"]))
                return QString("The %1 name \"%2\" is not valid. Use letters, digits, '.', '_' or '-', "
                               "starting with a letter or digit, up to %3 characters.")
                    .arg(section.name.chopped(1), id, QString::number(graphIdLimit));
            if (!body.findNode(NodeId::fromJson(entryObject["node"])) || !named)
                return "Invalid component interface.";
            if (ids.contains(id))
                return QString("Duplicate component %1 %2.").arg(section.name.chopped(1), id);
            if (section.name != "outputs" && targets.contains(where))
                return "The component exposes " + where + " twice.";
            if (section.name == "inputs" && fed.contains(where))
                return "Component input " + id + " is already connected inside the component.";
            ids.insert(id);
            targets.insert(where);
        }
    }
    return {};
}

std::optional<GraphView> checkedComponentBody(const Object& definition, QString& issue)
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

Object componentInterfaceEntry(const QJsonValue& list, const QString& id)
{
    for (auto itemValue : list.toArray())
        if (itemValue.toObject()["id"] == id)
            return itemValue.toObject();
    return {};
}

// Apply instance controls to the saved parameters of one component step.
Object componentParameters(const Object& component, const Object& inner, const Object& values)
{
    auto params{inner["params"].toObject()};
    for (auto itemValue : component["controls"].toArray())
    {
        auto entryObject{itemValue.toObject()};
        if (entryObject["node"] == inner["id"] && values.contains(entryObject["id"].toString()))
            params[entryObject["param"].toString()] = values[entryObject["id"].toString()];
    }
    return params;
}

} // namespace smartflow::detail
