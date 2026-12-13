#include "workspaceExecution.h"
#include "workspaceState.h"
#include <smartflow/validation.h>
#include <QFutureWatcher>
#include <QPointer>
#include <QtConcurrent/QtConcurrentRun>
#include <utility>

namespace smartflow
{
WorkspaceExecution::WorkspaceExecution(WorkspaceState& workspaceState, Object context, ExecutionOptions options,
                                       bool liveUpdates)
    : workspaceState(workspaceState), context(std::move(context)), settings(boundedExecution(options)),
      liveEnabled(liveUpdates)
{
    pendingTimer.setSingleShot(true);
    QObject::connect(&pendingTimer, &QTimer::timeout, &pendingTimer, [this] { runPending(); });
}

WorkspaceExecution::~WorkspaceExecution()
{
    pendingTimer.stop();
    ++generation;
    if (job)
    {
        job->watcher->blockSignals(true);
        requestStop();
        job->watcher->waitForFinished();
    }
}

ExecutionOptions WorkspaceExecution::boundedExecution(ExecutionOptions executionOptions)
{
    executionOptions.mode =
        executionOptions.mode == ExecutionOptions::Parallel ? ExecutionOptions::Parallel : ExecutionOptions::Sequential;
    executionOptions.maxThreads = qBound(1, executionOptions.maxThreads, 64);
    return executionOptions;
}

QString WorkspaceExecution::validationMessage(const Object& graph)
{
    // The registry is fixed for this workspace. The graph excludes the view and run settings.
    if (!validated || validated->graph != graph)
        validated = GraphValidation{graph, validate(graph, workspaceState.registry).join("\n")};
    return validated->message;
}

const Object& WorkspaceExecution::report() const
{
    return displayedReport;
}

ExecutionOptions WorkspaceExecution::options() const
{
    return settings;
}

bool WorkspaceExecution::liveUpdates() const
{
    return liveEnabled;
}

bool WorkspaceExecution::isRunning() const
{
    return status != Status::Idle;
}

bool WorkspaceExecution::isCancelling() const
{
    return status == Status::Cancelling;
}

void WorkspaceExecution::startInitialLiveRun()
{
    if (liveEnabled)
        deferLiveRun();
}

void WorkspaceExecution::invalidate(bool replacingGraph)
{
    // A queued manual request follows edits to its graph, but cannot start a replacement.
    if (replacingGraph)
        manualPending = false;
    ++generation;
    requestStop();
    status = Status::Idle;
    displayedReport = {};
    if (liveEnabled)
        deferLiveRun();
}

void WorkspaceExecution::setInputContext(Object next)
{
    if (next == context)
        return;
    invalidate();
    context = std::move(next);
    workspaceState.view->refreshRunState();
}

// Changing how steps are scheduled cancels the current run. Live updates then run it again.
void WorkspaceExecution::setExecution(ExecutionOptions next)
{
    next = boundedExecution(next);
    const bool changed{next.mode != settings.mode || next.maxThreads != settings.maxThreads};
    settings = next;
    workspaceState.view->syncScheduling();
    if (!changed || status != Status::Running)
        return;
    const QPointer<QTimer> alive{&pendingTimer};
    cancelRun();
    if (alive && liveEnabled)
        deferLiveRun();
}

void WorkspaceExecution::setLive(bool on)
{
    const bool changed{on != liveEnabled};
    liveEnabled = on;
    workspaceState.view->syncScheduling();
    if (!on)
    {
        livePending = false;
        if (manualPending && !job)
            pendingTimer.start(0); // a queued Run still starts after live updates are turned off
        else
            pendingTimer.stop();
    }
    else if (changed && !isRunning() && displayedReport.isEmpty())
        deferLiveRun();
}

void WorkspaceExecution::deferLiveRun()
{
    livePending = false;
    pendingTimer.start(80);
}

void WorkspaceExecution::runPending()
{
    if (job)
    {
        livePending = liveEnabled; // the current worker must finish before the next request can start
        return;
    }
    const bool manual{manualPending};
    livePending = manualPending = false;
    if (manual || liveEnabled)
        begin(!manual);
}

void WorkspaceExecution::resumePending()
{
    // Defer queued work until after the current completion callback has returned.
    if ((livePending || manualPending) && !job && !pendingTimer.isActive())
        pendingTimer.start(0);
}

void WorkspaceExecution::start()
{
    begin(false);
}

void WorkspaceExecution::begin(bool automatic)
{
    if (isRunning())
        return;
    const Object graph{workspaceState.ui->graph()};
    const QString issue{validationMessage(graph)};
    if (!issue.isEmpty())
    {
        if (!automatic)
            workspaceState.showIssue(issue);
        return;
    }
    if (job)
    {
        requestStop();
        if (automatic)
            livePending = true;
        else
            manualPending = true;
        return;
    }

    pendingTimer.stop(); // this run covers every request so far
    livePending = manualPending = false;
    const quint64 token{++generation};
    const auto stop{std::make_shared<std::atomic_bool>(false)};
    const auto workerCaches{std::make_shared<Caches>(caches)};
    auto watcher{new QFutureWatcher<Object>(&pendingTimer)};
    const Registry registrySnapshot{workspaceState.registry};
    const Object runContext{context};
    const ExecutionOptions options{settings};

    job = Job{stop, watcher};
    status = Status::Running;
    displayedReport = {};
    const QPointer<QTimer> alive{&pendingTimer};
    workspaceState.view->refreshRunState();
    if (!alive)
        return;

    QObject::connect(watcher, &QFutureWatcher<Object>::finished, watcher,
                     [this, token, workerCaches] { finish(token, *workerCaches); });
    watcher->setFuture(QtConcurrent::run(
        [this, watcher, graph, registrySnapshot, runContext, stop, token, workerCaches, options]
        {
            const ExecutionPlan plan{workerCaches->plans.prepare(graph, registrySnapshot)};
            return plan.run(
                runContext, *stop,
                [this, watcher, token](const Object& snapshot)
                {
                    QMetaObject::invokeMethod(
                        watcher, [this, token, snapshot] { publishProgress(token, snapshot); }, Qt::QueuedConnection);
                },
                &workerCaches->results, options);
        }));
}

void WorkspaceExecution::finish(quint64 token, Caches& completedCaches)
{
    QFutureWatcher<Object>* watcher{job->watcher};
    const Object result{watcher->result()};
    job.reset();
    watcher->deleteLater();
    // A superseded worker can still leave a reusable plan, settled results and cache evictions.
    caches = std::move(completedCaches);
    if (token != generation)
    {
        resumePending();
        return;
    }

    displayedReport = result;
    status = Status::Idle;
    const QPointer<QTimer> alive{&pendingTimer};
    workspaceState.view->refreshRunState();
    if (!alive)
        return;
    const auto issues{result.value("diagnostics").toArray()};
    if (token == generation && !issues.isEmpty())
    {
        workspaceState.showIssue(issues.first().toString());
        if (!alive)
            return;
    }
    resumePending();
    if (token == generation)
        emit workspaceState.ui->finished(result);
}

void WorkspaceExecution::publishProgress(quint64 token, const Object& snapshot)
{
    if (token != generation || !isRunning())
        return;
    displayedReport = snapshot;
    const QPointer<QTimer> alive{&pendingTimer};
    workspaceState.view->refreshProgress();
    if (alive && token == generation && isRunning())
        emit workspaceState.ui->progress(snapshot);
}

void WorkspaceExecution::requestStop()
{
    if (job)
        *job->stop = true;
}

void WorkspaceExecution::cancelRun()
{
    manualPending = false;
    requestStop();
    if (isRunning())
    {
        status = Status::Cancelling;
        workspaceState.view->refreshRunState();
    }
}
} // namespace smartflow
