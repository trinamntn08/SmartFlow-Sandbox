#include "workspaceLog.h"
#include "../flow/execution/runStatus.h"
#include "workspaceState.h"
#include <QLoggingCategory>
#include <QPointer>
#include <algorithm>
#include <limits>
#include <utility>

namespace smartflow
{
using applog::Event;
using applog::Level;

namespace
{
// A host gets warnings and errors, unless its filter rules ask for more.
Q_LOGGING_CATEGORY(workspaceMessages, "smartflow.workspace", QtWarningMsg)
} // namespace

static constexpr int detailLimit{8192};
static constexpr int messageLimit{256};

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

// The message with its IDs, and below it the details, such as a traceback. An issue has the same text in both.
static QString messageText(const Event& event)
{
    QStringList ids;
    for (const QLatin1StringView key :
         {log_fields::graphKey, log_fields::runKey, log_fields::nodeKey, log_fields::instanceKey})
    {
        const auto id{event.fields.value(key).toString()};
        if (!id.isEmpty())
            ids << key + ' ' + id;
    }
    QString text{event.message};
    if (!ids.isEmpty())
        text += " (" + ids.join(", ") + ')';
    if (!event.details.isEmpty() && event.details != event.message)
        text += '\n' + event.details;
    return text;
}

// These macros build the text only when somebody asked for this level.
static void sendMessage(const Event& event)
{
    if (event.level == Level::Info)
        qCInfo(workspaceMessages).noquote() << messageText(event);
    else if (event.level == Level::Warning)
        qCWarning(workspaceMessages).noquote() << messageText(event);
    else
        qCCritical(workspaceMessages).noquote() << messageText(event);
}

WorkspaceLog::WorkspaceLog(WorkspaceState& state)
    : LogModel{&state, "Node", log_fields::nodeKey}, state{state}, graphId{state.activeGraph().value("id").toString()}
{
    setObjectName("workspaceLog");
    connectState();
}

void WorkspaceLog::connectState()
{
    connect(&state, &WorkspaceState::workspaceAboutToBeReplaced, this, &WorkspaceLog::resetDocument);
    // A host can report an issue or start a run from documentOpened, before workspaceUpdated.
    connect(&state, &WorkspaceState::documentOpened, this,
            [this] { graphId = state.activeGraph().value("id").toString(); });
    connect(&state, &WorkspaceState::workspaceUpdated, this,
            [this](WorkspaceChanges changes)
            {
                if (!changes.testFlag(WorkspaceChange::Document))
                    return;
                const auto next{state.activeGraph().value("id").toString()};
                if (graphId != next)
                {
                    const QPointer<WorkspaceLog> alive{this};
                    resetDocument();
                    if (!alive)
                        return;
                    graphId = next;
                }
                else if (run && !state.execution.isRunning())
                    return recordRun(); // an edit invalidated the active run
                // Send what waited for this document.
                record({});
            });
    connect(&state, &WorkspaceState::issuesChanged, this, &WorkspaceLog::recordIssues);
    connect(&state, &WorkspaceState::recoveryIssueChanged, this, &WorkspaceLog::recordRecovery);
    connect(&state, &WorkspaceState::runStateChanged, this, &WorkspaceLog::recordRun);
    connect(&state, &WorkspaceState::runProgressChanged, this, &WorkspaceLog::recordRun);
}

LogEntry WorkspaceLog::entry(int row) const
{
    using namespace log_fields;
    const Event& event{eventAt(row)};
    const auto id{[&event](QLatin1StringView key) { return event.fields.value(key).toString(); }};
    return {event, event.time, id(graphKey), id(runKey), id(nodeKey), id(instanceKey)};
}

void WorkspaceLog::resetDocument()
{
    if (run)
        waiting.append(makeEvent(Level::Warning, "Run", "Run ended because another graph was opened"));
    run.reset();
    activeIssues.clear();
    recoveryIssue.clear();
    clear();
}

Event WorkspaceLog::makeEvent(Level level, const QString& category, const QString& message,
                              const QString& details) const
{
    Event event;
    event.time = QDateTime::currentDateTimeUtc();
    event.level = level;
    event.category = category;
    event.message = message;
    event.details = details;
    event.fields.insert(log_fields::graphKey, graphId);
    if (run && (category == "Run" || category == "Step"))
        event.fields.insert(log_fields::runKey, run->id);
    return event;
}

void WorkspaceLog::record(const QList<Event>& batch)
{
    const QList<Event> messages{std::exchange(waiting, {}) + batch};
    QList<Event> rows{batch};
    for (Event& row : rows)
    {
        if (row.category == "Step" && !row.details.isEmpty())
            row.message += ": " + row.details;
        row.message = bounded(row.message, messageLimit).simplified();
        row.details = bounded(row.details, detailLimit);
    }
    append(std::move(rows));
    // A message handler can change or delete this workspace, so callers do nothing after this either.
    for (const Event& message : messages)
        sendMessage(message);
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
    QList<Event> batch;
    for (qsizetype i{qMax(qsizetype{0}, issues.size() - rowLimit)}; i < issues.size(); ++i)
    {
        if (issues[i].isEmpty() || issues[i] == banner)
            continue;
        const QString issue{bounded(issues[i], detailLimit)};
        if (!activeIssues.contains(issue) && !current.contains(issue))
            batch.append(makeEvent(Level::Warning, "Workspace", issues[i], issues[i]));
        current.insert(issue);
    }
    activeIssues = std::move(current);
    record(batch);
}

void WorkspaceLog::recordRecovery(const QString& issue)
{
    const QString next{bounded(issue, detailLimit)};
    if (recoveryIssue == next)
        return;
    recoveryIssue = next;
    if (!next.isEmpty())
        record({makeEvent(Level::Warning, "Recovery", issue, issue)});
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
    while (first > 0 && eventAt(first - 1).sequence >= run->firstSequence)
    {
        Event& event{changeEvent(--first)};
        if (event.category == "Run")
            event.fields.insert(log_fields::runKey, run->id);
    }
    if (first < rowCount())
        emit dataChanged(index(first, 0), index(rowCount() - 1, columnCount() - 1));
}

void WorkspaceLog::recordSteps(const Object& report, QList<Event>& batch)
{
    using detail::StepStatus;
    struct Transition
    {
        double at;
        QString id;
        QString statusText;
        std::optional<StepStatus> status; // none for a text this version does not know
        QString reason;
    };

    QList<Transition> changes;
    const auto nodes{report.value("nodes").toObject()};
    for (auto step{run->started.begin()}; step != run->started.end();)
    {
        const auto fields{nodes.value(step.key()).toObject()};
        const auto statusText{fields.value("status").toString()};
        const std::optional<StepStatus> status{detail::statusFromText(statusText)};
        const bool running{status == StepStatus::Running};
        if (status == StepStatus::Waiting || status == StepStatus::Ready || (running && step.value()))
        {
            ++step;
            continue;
        }
        const double at{
            fields.value(running ? "startedMs" : "finishedMs").toDouble(std::numeric_limits<double>::max())};
        changes.append({at, step.key(), statusText, status, fields.value("reason").toString()});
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
        Level level{Level::Info};
        if (change.status == StepStatus::Failed)
        {
            level = Level::Error;
            ++run->failedSteps;
        }
        else if (change.status == StepStatus::Skipped || change.status == StepStatus::Cancelled)
            level = Level::Warning;
        Event event{makeEvent(level, "Step", "Step " + change.statusText, change.reason)};
        event.fields.insert(log_fields::nodeKey, change.id);
        event.fields.insert(log_fields::instanceKey, scopes.value(change.id).toObject().value("instance"));
        batch.append(std::move(event));
    }
}

void WorkspaceLog::recordRun()
{
    const WorkspaceExecution& execution{state.execution};
    if (!run)
    {
        if (!execution.isRunning())
            return;
        run.emplace();
        run->firstSequence = nextSequence();
        record({makeEvent(Level::Info, "Run", "Run started")});
        return;
    }
    QList<Event> batch;
    if (execution.isCancelling() && !run->cancelling)
    {
        run->cancelling = true;
        batch.append(makeEvent(Level::Warning, "Run", "Cancellation requested"));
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
        const std::optional<detail::RunPhase> phase{detail::phaseFromText(report.value("phase").toString())};
        if (report.isEmpty())
            batch.append(makeEvent(Level::Warning, "Run", "Run cancelled after a workspace change"));
        else if (phase == detail::RunPhase::Cancelled)
            batch.append(makeEvent(Level::Warning, "Run", "Run cancelled"));
        else if (phase == detail::RunPhase::Failed)
        {
            // RunnerReport appends each step failure first, followed by any run-level diagnostics.
            const QStringList issues{report.value("diagnostics").toVariant().toStringList()};
            batch.append(makeEvent(Level::Error, "Run", "Run failed", issues.mid(run->failedSteps).join('\n')));
        }
        else
            batch.append(makeEvent(Level::Info, "Run", "Run complete"));
        run.reset();
    }
    record(batch);
}
} // namespace smartflow
