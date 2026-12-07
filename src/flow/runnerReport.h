#pragma once
#include "stepRegistry.h"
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
    ComponentReports(const Object& graph, const Object& steps, const Object& scopes, const Registry& registry);
    ReportEntries snapshot(const Object& reports, const Object& outputs, const Object& values) const;
    // The flattened step of every exposed component output, in instance order.
    QStringList exposedSteps() const;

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
