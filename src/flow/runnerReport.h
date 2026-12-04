#pragma once
#include <smartflow/registry.h>

namespace smartflow::detail
{

Object partialPorts(const Object& contract, const QJsonValue& value);

struct ReportEntries
{
    Object nodes;
    Object outputs;
    Object values;
};

class ComponentReports
{
  public:
    ComponentReports(const Object& graph, const Object& steps, const Object& scopes, const Registry& registry);
    ReportEntries snapshot(Object& reports, const Object& outputs, Object& values) const;

  private:
    struct StepEntry
    {
        QString id;
        QString name;
    };

    struct ExposedOutput
    {
        QString id;
        QString step;
        QString port;
    };

    struct Group
    {
        QString id;
        QList<StepEntry> steps;
        QList<ExposedOutput> outputs;
    };

    const Object& steps;
    const Registry& registry;
    QList<Group> groups;
};

} // namespace smartflow::detail
