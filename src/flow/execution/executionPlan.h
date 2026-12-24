#pragma once
#include "runner.h"
#include "runnerReport.h"
#include "../stepDescriptors.h"
#include "../stepRegistry.h"
#include <QtCore/QElapsedTimer>
#include <QtCore/QHash>
#include <vector>

namespace smartflow
{
namespace detail
{
struct CompiledStep
{
    QString id;
    QString name;
    Object params;
    StepTypePorts ports;
    ExecutionPolicy policy;
    StepRegistration registration;
    QMap<QString, PortEndpoint> sources;
    QStringList producers;
    std::vector<int> consumers;
};
} // namespace detail

struct ExecutionPlan::Data
{
    Data(const Object& graph, const Registry& registry);
    Object run(const QElapsedTimer& clock, const Object& context, const std::atomic_bool& stop, const Observer& updates,
               Cache* cache, ExecutionOptions options) const;

    detail::ReportPlan reportPlan;
    Registry registry;
    std::vector<detail::CompiledStep> steps;
};
} // namespace smartflow
