#pragma once
#include <smartflow/types.h>
#include <QAbstractTableModel>
#include <QDateTime>
#include <QMap>
#include <QSet>
#include <deque>
#include <optional>

namespace smartflow
{
struct WorkspaceState;

/// @brief A display event. Execution data stays in the runner report.
struct LogEntry
{
    quint64 sequence;
    QDateTime timestamp;
    QString level;
    QString category;
    QString graphId;
    QString runId;
    QString nodeId;
    QString instanceId;
    QString message;
    QString details;
};

/// @brief Bounded, in-memory history for one workspace's active document.
class WorkspaceLog final : public QAbstractTableModel
{
    Q_OBJECT
  public:
    explicit WorkspaceLog(WorkspaceState& state);

    int rowCount(const QModelIndex& parent = {}) const override;
    int columnCount(const QModelIndex& parent = {}) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    const LogEntry& entry(int row) const;

  public slots:
    void clear();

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
    void recordIssues(const QStringList& issues);
    void recordRecovery(const QString& issue);
    void recordRun();
    void identifyRun(const Object& report);
    void recordSteps(const Object& report, QList<LogEntry>& batch);
    LogEntry makeEntry(QString level, QString category, QString message, QString details = {});
    void append(QList<LogEntry> batch);

    WorkspaceState& state;
    QString graphId;
    quint64 nextSequence{1};
    std::deque<LogEntry> entries;
    std::optional<Run> run;
    QSet<QString> activeIssues;
    QString recoveryIssue;
};
} // namespace smartflow
