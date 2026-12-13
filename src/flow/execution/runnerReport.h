#pragma once
#include "runner.h"
#include "../stepDescriptors.h"
#include <QtCore/QElapsedTimer>
#include <QtCore/QHash>
#include <QtCore/QStringList>

namespace smartflow::detail
{
struct CompiledStep;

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

/// @brief Report metadata shared by all runs of a compiled graph.
struct ReportPlan
{
    Object graph;
    QStringList diagnostics;
    Object scopes;
    ComponentReports components;
    QHash<NodeId, ContractPorts> componentProducerPorts;
};

/// @brief Builds one run's observed and final snapshots on its coordinator.
class RunnerReport
{
  public:
    RunnerReport(const ReportPlan& plan, qsizetype steps, const QElapsedTimer& clock, const Observer& updates);

    double elapsedMs() const;
    QJsonValue settled(const QString& id) const;
    QJsonValue preview(const QString& id) const;
    void setPreview(const QString& id, const QJsonValue& value);
    bool progress(const QString& id, double fraction);
    void waiting(const QString& id);
    void ready(const QString& id);
    void running(const QString& id);
    void settle(const CompiledStep& step, const QJsonValue& value, const Object& ports, bool reused, double at);
    void fail(const CompiledStep& step, const QString& reason, double at);
    void cancel(const QString& id, double at = -1);
    void skip(const QString& id);

    void publish();
    Object finish(bool stalled, bool stopped);
    Object snapshot() const;

  private:
    Object terminal(const QString& id, const QString& status, double at) const;
    const ReportPlan& plan;
    const QElapsedTimer& clock;
    const Observer& updates;
    QString runId;
    QStringList issues;
    QString phase;
    qsizetype total;
    int completed{0};
    bool observed{false};
    Object nodes;
    Object outputs;
    Object values;
};

} // namespace smartflow::detail
