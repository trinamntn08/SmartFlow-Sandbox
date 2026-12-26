#include "componentStorage.h"
#include "component.h"
#include "componentDefinition.h"
#include "componentStorageInternal.h"
#include "internal.h"
#include <QtCore/QHash>
#include <QtCore/QMap>
#include <QtCore/QSet>
#include <utility>

namespace smartflow::detail
{
using Definitions = QHash<QString, Object>;

struct ComponentFamily
{
    QMap<qint64, Object> versions;
    bool ambiguous{false};
};

static void addToFamily(QMap<QString, ComponentFamily>& families, const Object& definition)
{
    const VersionedReference reference{VersionedReference::fromJson(definition)};
    ComponentFamily& family{families[reference.id]};
    const Object previous{family.versions.value(reference.version)};
    if (previous == definition || !componentIssue(definition).isEmpty())
        return;
    if (previous.isEmpty())
        family.versions.insert(reference.version, definition);
    else
        family.ambiguous = true;
}

static void renamedComponent(const QString& id, const QString& fresh, QStringList* notices)
{
    if (!notices)
        return;
    const QString message{QString("The project has a different component under the same ID, so the opened "
                                  "one got a new ID: %1 is now %2.")
                              .arg(id, fresh)};
    if (!notices->contains(message))
        notices->append(message);
}

static void reserveDefinitionId(QSet<QString>& ids, const QJsonValue& value)
{
    const QJsonValue id{value.toObject()["id"]};
    if (identifier(id))
        ids.insert(id.toString());
}

static QSet<QString> reservedIds(const Array& graphs, const Array& library)
{
    QSet<QString> ids;
    for (const QJsonValue value : library)
        reserveDefinitionId(ids, value);
    for (const QJsonValue graphValue : graphs)
    {
        const auto graph{graphValue.toObject()};
        for (const QJsonValue value : graph.value("components").toArray())
            reserveDefinitionId(ids, value);
        for (const QJsonValue value : graph["nodes"].toArray())
        {
            const auto node{value.toObject()};
            if (isInstance(node))
            {
                reserveDefinitionId(ids, node["algorithm"]);
                reserveDefinitionId(ids, node["component"]);
            }
        }
    }
    return ids;
}

/// @brief Collects usable definitions by ID and version and retains opaque records for file round trips.
class ComponentLibrary
{
  public:
    enum class Source
    {
        Library,
        Project,
        Embedded,
        Import
    };

    explicit ComponentLibrary(QSet<QString> reserved) : reserved{std::move(reserved)} {}

    Object collect(const QJsonValue& value, QStringList* notices, Source source = Source::Library)
    {
        Object definition{value.toObject()};
        const QString key{referenceKey(definition)};
        const Object existing{usable.value(key)};
        if (!existing.isEmpty() && definition == existing)
            return existing;
        if (!componentIssue(definition).isEmpty())
        {
            if (source == Source::Project || !opaque[key].contains(value))
            {
                opaque[key].append(value);
                entries.append(value);
            }
            return {};
        }
        if (!existing.isEmpty())
        {
            const auto id{definition["id"].toString()};
            if (source == Source::Import)
                fail(QString("The project already has a different component %1 version %2.")
                         .arg(id)
                         .arg(definition["version"].toInteger()));
            const QString fresh{replacementId(id, {definition})};
            definition["id"] = fresh;
            renamedComponent(id, fresh, notices);
            if (usable.value(referenceKey(definition)) == definition)
                return definition;
        }
        usable.insert(referenceKey(definition), definition);
        reserved.insert(definition["id"].toString());
        entries.append(definition);
        return definition;
    }

    Object fromGraph(Object graph, QStringList* notices)
    {
        graph = separateConflictingFamilies(std::move(graph), notices);
        Definitions local;
        for (const QJsonValue value : graph.value("components").toArray())
        {
            const Object definition{collect(value, notices)};
            const QString key{referenceKey(value.toObject())};
            if (!definition.isEmpty() && !local.contains(key))
                local.insert(key, definition);
        }
        if (graph.value("components").isArray())
            graph.remove("components");
        if (!graph.value("nodes").isArray())
            return graph;

        Array nodes = graph["nodes"].toArray();
        for (qsizetype index{0}; index < nodes.size(); ++index)
        {
            auto node{nodes.at(index).toObject()};
            if (!isSupportedInstance(node))
                continue;
            auto reference{node["algorithm"].toObject()};
            const QJsonValue embedded{node.value("component")};
            Object definition;
            if (embedded.isUndefined())
                definition = local.value(referenceKey(reference));
            else if (VersionedReference::fromJson(embedded.toObject()) == VersionedReference::fromJson(reference))
            {
                definition = collect(embedded, notices, Source::Embedded);
                if (definition.isEmpty())
                    node.remove("component"); // Retain the opaque definition only in the library.
            }
            if (!definition.isEmpty())
            {
                reference["id"] = definition["id"];
                node["algorithm"] = reference;
                node["component"] = definition;
            }
            nodes[index] = node;
        }
        graph["nodes"] = nodes;
        return graph;
    }

    Object embedReferences(Object graph) const;

    Array toArray() const
    {
        return entries;
    }

  private:
    QString replacementId(const QString& id, const QList<Object>& definitions) const;
    Object separateConflictingFamilies(Object graph, QStringList* notices);

    QSet<QString> reserved;
    Definitions usable;
    QHash<QString, QList<QJsonValue>> opaque;
    Array entries;
};

QString ComponentLibrary::replacementId(const QString& id, const QList<Object>& definitions) const
{
    for (int suffix{2};; ++suffix)
    {
        const QString ending{"-" + QString::number(suffix)};
        const QString fresh{id.left(80 - ending.size()) + ending};
        if (!reserved.contains(fresh))
            return fresh;
        bool matches{false};
        bool conflicts{false};
        for (Object definition : definitions)
        {
            definition["id"] = fresh;
            const Object prior{usable.value(referenceKey(definition))};
            if (prior.isEmpty())
                continue;
            if (prior != definition)
            {
                conflicts = true;
                break;
            }
            matches = true;
        }
        if (matches && !conflicts)
            return fresh;
    }
}

Object ComponentLibrary::separateConflictingFamilies(Object graph, QStringList* notices)
{
    if (usable.isEmpty())
        return graph;

    auto components = graph.value("components").toArray();
    auto nodes = graph.value("nodes").toArray();
    QList<Object> incoming;
    QSet<QString> conflictingIds;
    const auto candidate = [&](Object definition)
    {
        if (definition.isEmpty())
            return;
        const Object prior{usable.value(referenceKey(definition))};
        if (!prior.isEmpty() && prior != definition)
            conflictingIds.insert(definition["id"].toString());
        incoming.append(std::move(definition));
    };
    for (const QJsonValue value : components)
        candidate(value.toObject());
    for (const QJsonValue value : nodes)
    {
        const auto node{value.toObject()};
        const Object definition{componentOf(node)};
        if (isSupportedInstance(node) &&
            VersionedReference::fromJson(definition) == VersionedReference::fromJson(node["algorithm"].toObject()))
            candidate(definition);
    }
    if (conflictingIds.isEmpty())
        return graph;
    QMap<QString, ComponentFamily> families;
    for (const Object& definition : incoming)
        if (conflictingIds.contains(definition["id"].toString()))
            addToFamily(families, definition);

    QHash<QString, QString> moved;
    for (auto entry{families.cbegin()}; entry != families.cend(); ++entry)
    {
        const ComponentFamily& family{entry.value()};
        if (family.ambiguous || family.versions.size() < 2)
            continue;
        bool conflicts{false};
        for (const Object& definition : family.versions)
        {
            const Object prior{usable.value(referenceKey(definition))};
            if (!prior.isEmpty() && prior != definition)
            {
                conflicts = true;
                break;
            }
        }
        if (!conflicts)
            continue;
        const QString fresh{replacementId(entry.key(), family.versions.values())};
        reserved.insert(fresh);
        moved.insert(entry.key(), fresh);
        renamedComponent(entry.key(), fresh, notices);
    }
    if (moved.isEmpty())
        return graph;

    for (qsizetype index{0}; index < components.size(); ++index)
    {
        auto definition{components.at(index).toObject()};
        const VersionedReference reference{VersionedReference::fromJson(definition)};
        if (moved.contains(reference.id) &&
            families.value(reference.id).versions.value(reference.version) == definition)
        {
            definition["id"] = moved.value(reference.id);
            components[index] = definition;
        }
    }
    for (qsizetype index{0}; index < nodes.size(); ++index)
    {
        auto node{nodes.at(index).toObject()};
        if (!isSupportedInstance(node))
            continue;
        auto algorithm{node["algorithm"].toObject()};
        const VersionedReference reference{VersionedReference::fromJson(algorithm)};
        if (!moved.contains(reference.id))
            continue;
        const Object original{families.value(reference.id).versions.value(reference.version)};
        if (original.isEmpty() || (node.contains("component") && componentOf(node) != original))
            continue;
        algorithm["id"] = moved.value(reference.id);
        node["algorithm"] = algorithm;
        if (node.contains("component"))
        {
            Object definition{original};
            definition["id"] = algorithm["id"];
            node["component"] = definition;
        }
        nodes[index] = node;
    }
    if (graph.value("components").isArray())
        graph["components"] = components;
    graph["nodes"] = nodes;
    return graph;
}

static QStringList unresolvedComponents(const Object& graph)
{
    QStringList keys;
    for (const QJsonValue value : graph["nodes"].toArray())
    {
        const auto node{value.toObject()};
        if (isSupportedInstance(node) && !node.contains("component"))
            keys.append(referenceKey(node["algorithm"].toObject()));
    }
    return keys;
}

static Object withReferencesResolved(Object graph, const Definitions& definitions)
{
    if (definitions.isEmpty() || !graph.value("nodes").isArray())
        return graph;
    Array nodes = graph["nodes"].toArray();
    bool changed{false};
    for (qsizetype index{0}; index < nodes.size(); ++index)
    {
        auto node{nodes.at(index).toObject()};
        if (!isSupportedInstance(node) || node.contains("component"))
            continue;
        const Object definition{definitions.value(referenceKey(node["algorithm"].toObject()))};
        if (definition.isEmpty())
            continue;
        node["component"] = definition;
        nodes[index] = node;
        changed = true;
    }
    if (changed)
        graph["nodes"] = nodes;
    return graph;
}

static Object withOpaqueDefinitions(Object graph, const QHash<QString, QList<QJsonValue>>& opaque)
{
    if (opaque.isEmpty() || (graph.contains("components") && !graph.value("components").isArray()))
        return graph;
    auto portable = graph.value("components").toArray();
    QSet<QString> included;
    for (const QJsonValue value : graph.value("nodes").toArray())
    {
        const auto node{value.toObject()};
        if (!isInstance(node))
            continue;
        const QString key{referenceKey(node["algorithm"].toObject())};
        if (included.contains(key))
            continue;
        for (const QJsonValue definition : opaque.value(key))
            if (!portable.contains(definition))
                portable.append(definition);
        included.insert(key);
    }
    if (!portable.isEmpty())
        graph["components"] = portable;
    return graph;
}

Object ComponentLibrary::embedReferences(Object graph) const
{
    return withReferencesResolved(withOpaqueDefinitions(std::move(graph), opaque), usable);
}

Object embedProjectComponents(Object graph, const Array& library, bool preserveOpaque)
{
    if (library.isEmpty())
        return graph;
    const QStringList keys{unresolvedComponents(graph)};
    if (keys.isEmpty())
        return graph;
    const QSet<QString> wanted{keys.cbegin(), keys.cend()};
    Definitions definitions;
    QHash<QString, QList<QJsonValue>> opaque;
    for (const QJsonValue value : library)
    {
        const auto definition{value.toObject()};
        const QString key{referenceKey(definition)};
        if (!wanted.contains(key) || (!preserveOpaque && definitions.contains(key)))
            continue;
        if (componentIssue(definition).isEmpty())
        {
            if (!definitions.contains(key))
                definitions.insert(key, definition);
        }
        else if (preserveOpaque)
            opaque[key].append(value);
    }
    return withReferencesResolved(withOpaqueDefinitions(std::move(graph), opaque), definitions);
}

void collectGraphComponents(Array& graphs, Array& definitions, QStringList* notices, const Object* added)
{
    QSet<QString> reserved{reservedIds(graphs, definitions)};
    if (added)
        reserveDefinitionId(reserved, *added);
    ComponentLibrary library{std::move(reserved)};
    for (const QJsonValue value : definitions)
        library.collect(value, notices, ComponentLibrary::Source::Project);
    Array collected;
    for (const QJsonValue value : graphs)
        collected.append(library.fromGraph(value.toObject(), notices));
    if (added)
        library.collect(*added, notices, ComponentLibrary::Source::Import);
    definitions = library.toArray();
    graphs = {};
    for (const QJsonValue value : collected)
        graphs.append(library.embedReferences(value.toObject()));
}

Object graphWithComponentReferences(Object graph)
{
    if (graph.value("components").isArray())
        graph.remove("components");
    if (!graph.value("nodes").isArray())
        return graph;
    Array nodes = graph["nodes"].toArray();
    for (qsizetype index{0}; index < nodes.size(); ++index)
    {
        auto node{nodes.at(index).toObject()};
        const Object embedded{componentOf(node)};
        if (!isSupportedInstance(node) || embedded.isEmpty() ||
            !(VersionedReference::fromJson(embedded) == VersionedReference::fromJson(node["algorithm"].toObject())))
            continue;
        node.remove("component");
        nodes[index] = node;
    }
    graph["nodes"] = nodes;
    return graph;
}
} // namespace smartflow::detail

namespace smartflow
{
Object graphForFile(Object graph)
{
    if (!graph.value("nodes").isArray())
        return graph;
    Array graphs{graph};
    Array definitions;
    detail::collectGraphComponents(graphs, definitions, nullptr, nullptr);
    graph = detail::graphWithComponentReferences(graphs.at(0).toObject());
    if (!definitions.isEmpty())
        graph["components"] = definitions;
    return graph;
}

Object graphFromFile(Object graph)
{
    const auto components = graph.value("components").toArray();
    if (components.isEmpty() || !graph.value("nodes").isArray())
        return graph;
    Object hydrated{detail::embedProjectComponents(graph, components)};
    QHash<QString, Object> embedded;
    for (const QJsonValue value : hydrated["nodes"].toArray())
    {
        const auto node{value.toObject()};
        const Object definition{componentOf(node)};
        if (detail::isSupportedInstance(node) && !definition.isEmpty() &&
            detail::VersionedReference::fromJson(definition) ==
                detail::VersionedReference::fromJson(node["algorithm"].toObject()))
            embedded.insert(detail::referenceKey(definition), definition);
    }
    Array remaining;
    QSet<QString> conflicts;
    for (const QJsonValue value : components)
    {
        const auto definition{value.toObject()};
        const QString key{detail::referenceKey(definition)};
        if (embedded.contains(key) && embedded.value(key) != definition && componentIssue(definition).isEmpty())
            conflicts.insert(key);
    }
    for (const QJsonValue value : components)
    {
        const auto definition{value.toObject()};
        const QString key{detail::referenceKey(definition)};
        if (conflicts.contains(key) || !embedded.contains(key) || embedded.value(key) != definition)
            remaining.append(value);
    }
    if (remaining.isEmpty())
        hydrated.remove("components");
    else
        hydrated["components"] = remaining;
    return hydrated;
}
} // namespace smartflow
