#pragma once
#include "runner.h"
#include "../graphTypes.h"
#include "../stepRegistry.h"
#include <QtCore/QElapsedTimer>
#include <QtCore/QHash>
#include <QtCore/QMap>
#include <QtCore/QStringList>
#include <optional>

namespace smartflow::detail
{
struct CompiledStep;

/// @brief The state of a step or component instance in a run. The report holds it as text.
enum class StepStatus
{
    Waiting,
    Ready,
    Running,
    Reused,
    Complete,
    Failed,
    Skipped,
    Cancelled
};

QString statusText(StepStatus status);
std::optional<StepStatus> statusFromText(const QString& text);

/// @brief Combines the reports of a component's steps into one report for the instance.
class InstanceSummary
{
  public:
    void add(const QString& stepName, const Object& report);
    bool settled() const;
    StepStatus status() const;
    Object report() const;

  private:
    int settledSteps() const;

    QMap<StepStatus, int> counts;
    int steps{0};
    double fraction{0};
    double readyMs{-1}; // A negative time is unknown.
    double startedMs{-1};
    double finishedMs{-1};
    QStringList reasons;
};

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
                           const QHash<NodeId, QList<Port>>& stepOutputs, bool includeUnsettled) const;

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
    QHash<NodeId, QList<Port>> componentStepOutputs;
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
    Object terminal(const QString& id, StepStatus status, double at) const;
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
