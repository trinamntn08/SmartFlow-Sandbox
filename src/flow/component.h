#pragma once
#include <smartflow/stepRegistry.h>
#include <smartflow/types.h>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <optional>

namespace smartflow
{
// Holds a component definition, including unavailable or unrecognized data. Construction and replace
// retain the input; issue() reports structural problems without discarding it. Accessors return copies.
class Component
{
  public:
    explicit Component(Object definition);
    static Component fromGraph(const Object& graph, const Registry& registry, QStringList nodes, QString id,
                               QString title, const Object& choice);

    Object definition() const;
    void replace(Object definition);
    QString issue() const;
    Object instance(QString nodeId, Object params = {}) const;
    Object collapse(const Object& graph, QStringList nodes, QString instanceId) const;

  private:
    Object definitionData;
};

// Declarations of any node: the registered ones for a step, the exposed interface for an instance. Empty
// when the registration is unavailable or the component is invalid. An instance's step has no methods.
std::optional<Step> stepOf(const Registry& registry, const Object& node);
std::optional<Method> methodOf(const Registry& registry, const Object& node);

// A component packages a small graph behind chosen ports and parameters:
// {componentVersion:1, id, version, title, graph:<schema 2 graph without instances>,
//  inputs:[{id,node,port}], outputs:[{id,node,port}], controls:[{id,node,param}]}.
// An instance is a graph node with the step type smartflow.component@1, the component's id and version
// as its "algorithm" reference and params {controlId:value}. It embeds its definition under "component" in memory.
// Its ports are the exposed input and output IDs.
QString componentIssue(const Object& component);
bool isInstance(const Object& node);
Object componentOf(const Object& node);
Array componentSteps(const Object& node);
Array componentOutputs(const Object& node);
Object instanceNode(const Object& component, QString nodeId, Object params = {});

// What the chosen nodes could expose: {inputs,outputs:[{id,node,port,schema,required,exposed}],
// controls:[{id,node,param,exposed}]}. A required row is connected to a node outside the choice.
Object componentCandidates(const Object& graph, const Registry&, QStringList nodes);
// Builds a definition from the chosen nodes and the candidate rows to expose (a row with exposed:false
// is left out). Throws when the interface is invalid or leaves a needed input unconnected.
Object makeComponent(const Object& graph, const Registry&, QStringList nodes, QString id, QString title,
                     const Object& choice);
// Replaces the chosen nodes by one instance, or an instance by its steps. Both throw when the graph and
// the component do not fit. ids receives {body node: new node ID}.
Object collapsed(const Object& graph, QStringList nodes, const Object& component, QString instanceId);
Object expanded(const Object& graph, QString instanceId, Object* ids = nullptr);
// The graph as it runs: {graph, scopes {stepId:{instance,node}}, issues []}. A step of an instance has
// the ID instance.node, or c.<hash> when that would be longer than 80 characters.
Object flattened(const Object& graph);
} // namespace smartflow
