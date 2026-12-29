#pragma once
#include "../applog/panel/logModel.h"
#include <smartflow/types.h>
#include <QMap>
#include <QSet>
#include <optional>

namespace smartflow
{
struct WorkspaceState;

// Where an event of the workspace keeps its IDs in Event::fields.
namespace log_fields
{
inline constexpr QLatin1StringView graphKey{"graph"};
inline constexpr QLatin1StringView runKey{"run"};
inline constexpr QLatin1StringView nodeKey{"node"};
inline constexpr QLatin1StringView instanceKey{"instance"};
} // namespace log_fields

/// @brief An event with its IDs as plain values, for selecting a node and for tests. Execution data stays in the
/// runner report.
struct LogEntry : applog::Event
{
    QDateTime timestamp;
    QString graphId;
    QString runId;
    QString nodeId;
    QString instanceId;
};

/// @brief Turns the issues and runs of one workspace's active document into log events.
class WorkspaceLog final : public applog::LogModel
{
    Q_OBJECT
  public:
    explicit WorkspaceLog(WorkspaceState& state);
    LogEntry entry(int row) const;

  private:
    struct Run
    {
        quint64 firstSequence;
        QString id;
        bool cancelling{false};
        QMap<QString, bool> started; // Unsettled steps only.
        qsizetype failedSteps{0};
    };

    void connectState();
    void resetDocument();
    // Adds the events to the table, shortened, and sends each one to the Qt logging category smartflow.workspace.
    // The message has the whole text, because a log can only hide a secret that it sees complete.
    void record(const QList<applog::Event>& batch);
    void recordIssues(const QStringList& issues);
    void recordRecovery(const QString& issue);
    void recordRun();
    void identifyRun(const Object& report);
    void recordSteps(const Object& report, QList<applog::Event>& batch);
    applog::Event makeEvent(applog::Level level, const QString& category, const QString& message,
                            const QString& details = {}) const;

    WorkspaceState& state;
    QString graphId;
    // clear() keeps the rest, so that a later snapshot cannot replay entries that the user cleared.
    std::optional<Run> run;
    QList<applog::Event> waiting; // messages about the old document, sent when the new one is in place
    QSet<QString> activeIssues;
    QString recoveryIssue;
};
} // namespace smartflow
