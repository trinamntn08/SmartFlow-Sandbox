#pragma once
#include <smartflow/flow.h>

namespace smartflow::detail
{

Object partialPorts(const Object& contract, const QJsonValue& value);

struct ReportEntries
{
    Object nodes, outputs, values;
};

class ComponentReports
{
  public:
    ComponentReports(const Object& graph, const Object& steps, const Object& scopes, const Registry& registry);
    ReportEntries snapshot(Object& reports, const Object& outputs, Object& values) const;

  private:
    struct StepEntry
    {
        QString id, name;
    };

    struct ExposedOutput
    {
        QString id, step, port;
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
