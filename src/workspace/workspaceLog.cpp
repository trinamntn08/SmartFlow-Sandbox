#include "workspaceLog.h"
#include "workspaceState.h"
#include <QPointer>
#include <algorithm>
#include <limits>
#include <utility>

namespace smartflow
{
static constexpr int historyLimit{2000};
static constexpr int detailLimit{8192};
static constexpr int messageLimit{256};
static constexpr const char* headers[]{"Time", "Level", "Category", "Node", "Message"};

// Keep both the start of a traceback and its final exception, without splitting surrogate pairs.
static QString bounded(const QString& text, int limit)
{
    if (text.size() <= limit)
        return text;
    int first{limit / 2};
    int last{limit - first - 5};
    if (text.at(first - 1).isHighSurrogate())
        --first;
    if (text.at(text.size() - last).isLowSurrogate())
        --last;
    return text.left(first) + " ... " + text.right(last);
}

WorkspaceLog::WorkspaceLog(WorkspaceState& state)
    : QAbstractTableModel{&state}, state{state}, graphId{state.activeGraph().value("id").toString()}
{
    setObjectName("workspaceLog");
    connectState();
}

void WorkspaceLog::connectState()
{
    connect(&state, &WorkspaceState::workspaceAboutToBeReplaced, this, &WorkspaceLog::resetDocument);
    connect(&state, &WorkspaceState::workspaceUpdated, this,
            [this](WorkspaceChanges changes)
            {
                if (!changes.testFlag(WorkspaceChange::Document))
                    return;
                const auto next{state.activeGraph().value("id").toString()};
                if (graphId != next)
                {
                    graphId = next;
                    resetDocument();
                }
                else if (run && !state.execution.isRunning())
                    recordRun(); // an edit invalidated the active run
            });
    connect(&state, &WorkspaceState::issuesChanged, this, &WorkspaceLog::recordIssues);
    connect(&state, &WorkspaceState::recoveryIssueChanged, this, &WorkspaceLog::recordRecovery);
    connect(&state, &WorkspaceState::runStateChanged, this, &WorkspaceLog::recordRun);
    connect(&state, &WorkspaceState::runProgressChanged, this, &WorkspaceLog::recordRun);
}

int WorkspaceLog::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : int(entries.size());
}

int WorkspaceLog::columnCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : int(std::size(headers));
}

QVariant WorkspaceLog::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation == Qt::Horizontal && role == Qt::DisplayRole && section >= 0 && section < columnCount())
        return QString::fromLatin1(headers[section]);
    return {};
}

const LogEntry& WorkspaceLog::entry(int row) const
{
    return entries.at(row);
}

QVariant WorkspaceLog::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() >= rowCount())
        return {};
    const LogEntry& item{entry(index.row())};
    if (role == Qt::AccessibleDescriptionRole && index.column() == 4)
        return item.details;
    if (role != Qt::DisplayRole)
        return {};
    switch (index.column())
    {
    case 0:
        return item.timestamp.toLocalTime().toString("HH:mm:ss.zzz");
    case 1:
        return item.level;
    case 2:
        return item.category;
    case 3:
        return item.nodeId;
    case 4:
        return item.message;
    default:
        return {};
    }
}

void WorkspaceLog::resetDocument()
{
    run.reset();
    activeIssues.clear();
    recoveryIssue.clear();
    clear();
}

void WorkspaceLog::clear()
{
    // Keep progress and issue cursors so a later snapshot cannot replay cleared entries.
    if (entries.empty())
        return;
    beginResetModel();
    entries.clear();
    endResetModel();
}

LogEntry WorkspaceLog::makeEntry(QString level, QString category, QString message, QString details)
{
    LogEntry item{nextSequence++,
                  QDateTime::currentDateTimeUtc(),
                  std::move(level),
                  std::move(category),
                  graphId,
                  {},
                  {},
                  {},
                  bounded(message, messageLimit).simplified(),
                  bounded(details, detailLimit)};
    if (run && (item.category == "Run" || item.category == "Step"))
        item.runId = run->id;
    return item;
}

void WorkspaceLog::append(QList<LogEntry> batch)
{
    if (batch.isEmpty())
        return;
    if (batch.size() > historyLimit)
        batch.remove(0, batch.size() - historyLimit);
    const int overflow{rowCount() + int(batch.size()) - historyLimit};
    if (overflow > 0)
    {
        const QPointer<WorkspaceLog> alive{this};
        beginRemoveRows({}, 0, overflow - 1);
        entries.erase(entries.begin(), entries.begin() + overflow);
        endRemoveRows();
        if (!alive)
            return;
    }
    beginInsertRows({}, rowCount(), rowCount() + int(batch.size()) - 1);
    for (LogEntry& item : batch)
        entries.push_back(std::move(item));
    endInsertRows();
}

void WorkspaceLog::recordIssues(const QStringList& issues)
{
    if (issues.isEmpty())
    {
        activeIssues.clear();
        return;
    }
    // WorkspaceExecution also shows the first run diagnostic in the banner.
    const auto diagnostics = state.execution.report().value("diagnostics").toArray();
    const QString banner{diagnostics.isEmpty() ? QString{} : diagnostics.first().toString()};
    QSet<QString> current;
    QList<LogEntry> batch;
    for (qsizetype i{qMax(qsizetype{0}, issues.size() - historyLimit)}; i < issues.size(); ++i)
    {
        if (issues[i].isEmpty() || issues[i] == banner)
            continue;
        const QString issue{bounded(issues[i], detailLimit)};
        if (!activeIssues.contains(issue) && !current.contains(issue))
            batch.append(makeEntry("Warning", "Workspace", issue, issue));
        current.insert(issue);
    }
    activeIssues = std::move(current);
    append(std::move(batch));
}

void WorkspaceLog::recordRecovery(const QString& issue)
{
    const QString next{bounded(issue, detailLimit)};
    if (recoveryIssue == next)
        return;
    recoveryIssue = next;
    if (!next.isEmpty())
        append({makeEntry("Warning", "Recovery", next, next)});
}

void WorkspaceLog::identifyRun(const Object& report)
{
    run->id = report.value("id").toString();
    // The first snapshot lists every step. Ignore component summaries, which repeat their inner steps.
    QSet<QString> instances;
    const auto scopes{report.value("scopes").toObject()};
    for (auto scope{scopes.constBegin()}; scope != scopes.constEnd(); ++scope)
        instances.insert(scope.value().toObject().value("instance").toString());
    const auto nodes{report.value("nodes").toObject()};
    for (auto node{nodes.constBegin()}; node != nodes.constEnd(); ++node)
    {
        const QString id{node.key()};
        if (!instances.contains(id))
            run->started.insert(id, false);
    }

    // The worker allocates its run ID after the UI has already announced the start.
    int first{rowCount()};
    while (first > 0 && entries[first - 1].sequence >= run->firstSequence)
    {
        LogEntry& item{entries[--first]};
        if (item.category == "Run")
            item.runId = run->id;
    }
    if (first < rowCount())
        emit dataChanged(index(first, 0), index(rowCount() - 1, columnCount() - 1));
}

void WorkspaceLog::recordSteps(const Object& report, QList<LogEntry>& batch)
{
    struct Transition
    {
        double at;
        QString id;
        QString status;
        QString reason;
    };

    QList<Transition> changes;
    const auto nodes{report.value("nodes").toObject()};
    for (auto step{run->started.begin()}; step != run->started.end();)
    {
        const auto fields{nodes.value(step.key()).toObject()};
        const auto status{fields.value("status").toString()};
        const bool running{status == "running"};
        if (status == "waiting" || status == "ready" || (running && step.value()))
        {
            ++step;
            continue;
        }
        const double at{
            fields.value(running ? "startedMs" : "finishedMs").toDouble(std::numeric_limits<double>::max())};
        changes.append({at, step.key(), status, fields.value("reason").toString()});
        if (running)
        {
            step.value() = true;
            ++step;
        }
        else
            step = run->started.erase(step);
    }

    // A snapshot can include multiple events. Downstream skips have no time and follow their cause.
    std::stable_sort(changes.begin(), changes.end(),
                     [](const Transition& a, const Transition& b) { return a.at < b.at; });
    const auto scopes{report.value("scopes").toObject()};
    for (const Transition& change : std::as_const(changes))
    {
        QString level{"Info"};
        if (change.status == "failed")
        {
            level = "Error";
            ++run->failedSteps;
        }
        else if (change.status == "skipped" || change.status == "cancelled")
            level = "Warning";
        QString message{"Step " + change.status};
        if (!change.reason.isEmpty())
            message += ": " + bounded(change.reason, messageLimit);
        LogEntry item{makeEntry(level, "Step", message, change.reason)};
        item.nodeId = change.id;
        item.instanceId = scopes.value(change.id).toObject().value("instance").toString();
        batch.append(std::move(item));
    }
}

void WorkspaceLog::recordRun()
{
    const WorkspaceExecution& execution{state.execution};
    if (!run)
    {
        if (!execution.isRunning())
            return;
        // A host can start the accepted graph from documentOpened before workspaceUpdated.
        graphId = state.activeGraph().value("id").toString();
        run.emplace();
        run->firstSequence = nextSequence;
        append({makeEntry("Info", "Run", "Run started")});
        return;
    }
    QList<LogEntry> batch;
    if (execution.isCancelling() && !run->cancelling)
    {
        run->cancelling = true;
        batch.append(makeEntry("Warning", "Run", "Cancellation requested"));
    }
    const Object& report{execution.report()};
    if (!report.isEmpty())
    {
        if (run->id.isEmpty())
        {
            const QPointer<WorkspaceLog> alive{this};
            identifyRun(report);
            if (!alive || !run)
                return;
        }
        recordSteps(report, batch);
    }
    if (!execution.isRunning())
    {
        const auto phase{report.value("phase").toString()};
        if (report.isEmpty())
            batch.append(makeEntry("Warning", "Run", "Run cancelled after a workspace change"));
        else if (phase == "cancelled")
            batch.append(makeEntry("Warning", "Run", "Run cancelled"));
        else if (phase == "failed")
        {
            // RunnerReport appends each step failure first, followed by any run-level diagnostics.
            const auto issues = report.value("diagnostics").toArray();
            QString details;
            for (qsizetype i{run->failedSteps}; i < issues.size() && details.size() < detailLimit; ++i)
            {
                if (!details.isEmpty())
                    details += '\n';
                details += bounded(issues.at(i).toString(), detailLimit);
            }
            batch.append(makeEntry("Error", "Run", "Run failed", details));
        }
        else
            batch.append(makeEntry("Info", "Run", "Run complete"));
        run.reset();
    }
    append(std::move(batch));
}
} // namespace smartflow
