#pragma once
#include "stepDescriptors.h"
#include <QtCore/QHash>
#include <QtCore/QStringList>

namespace smartflow::detail
{

struct ReportEntries
{
    Object nodes;
    Object outputs;
    Object values;
};

class ComponentReports
{
  public:
    ComponentReports() = default;
    ComponentReports(const Object& graph, const Object& scopes);
    ReportEntries snapshot(const Object& reports, const Object& outputs, const Object& settledValues,
                           const QHash<NodeId, ContractPorts>& declarations, bool includeUnsettled) const;

  private:
    struct StepEntry
    {
        QString id;
        QString name;
    };

    struct ExposedOutput
    {
        QString id;
        PortEndpoint source;
    };

    struct Group
    {
        QString id;
        QList<StepEntry> steps;
        QList<ExposedOutput> outputs;
    };

    QList<Group> groups;
};

} // namespace smartflow::detail
