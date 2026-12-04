#pragma once
#include "flow.h"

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
} // namespace smartflow
