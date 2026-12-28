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
    connectPendingTimer();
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

void WorkspaceExecution::connectPendingTimer()
{
    QObject::connect(&pendingTimer, &QTimer::timeout, &pendingTimer, [this] { runPending(); });
}

ExecutionOptions WorkspaceExecution::boundedExecution(ExecutionOptions executionOptions)
{
    executionOptions.mode =
        executionOptions.mode == ExecutionOptions::Parallel ? ExecutionOptions::Parallel : ExecutionOptions::Sequential;
    executionOptions.maxThreads = qBound(1, executionOptions.maxThreads, runThreadLimit);
    return executionOptions;
}

QStringList WorkspaceExecution::validationIssues(const Object& graph)
{
    // The registry is fixed for this workspace. The graph excludes the view and run settings.
    if (!validated || validated->graph != graph)
        validated = GraphValidation{graph, validate(graph, workspaceState.registry)};
    return validated->issues;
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

bool WorkspaceExecution::isWaiting() const
{
    return pending.manual && job && !isRunning();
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
        pending.manual = false;
    ++generation;
    requestStop();
    status = Status::Idle;
    clearReport();
    if (liveEnabled)
        deferLiveRun();
    else if (!pending.manual)
        pendingTimer.stop();
}

void WorkspaceExecution::clearReport()
{
    runInvalidationPending |= !displayedReport.isEmpty();
    displayedReport = {};
}

void WorkspaceExecution::announceRunInvalidation()
{
    if (announcingRunInvalidation || !runInvalidationPending)
        return;
    Q_ASSERT(displayedReport.isEmpty());
    runInvalidationPending = false;
    announcingRunInvalidation = true;
    const QPointer<QTimer> alive{&pendingTimer};
    emit workspaceState.lastRunInvalidated();
    if (alive)
    {
        announcingRunInvalidation = false;
        resumePending();
    }
}

void WorkspaceExecution::setInputContext(Object next)
{
    if (next == context)
        return;
    invalidate();
    context = std::move(next);
    const QPointer<WorkspaceState> alive{&workspaceState};
    workspaceState.notifyRunState();
    if (alive)
        announceRunInvalidation();
}

// Changing how steps are scheduled cancels the current run. Live updates then run it again.
void WorkspaceExecution::setOptions(ExecutionOptions next)
{
    next = boundedExecution(next);
    const bool changed{next.mode != settings.mode || next.maxThreads != settings.maxThreads};
    settings = next;
    const QPointer<QTimer> alive{&pendingTimer};
    emit workspaceState.schedulingChanged();
    if (!alive || !changed || status != Status::Running)
        return;
    if (liveEnabled)
        deferLiveRun();
    stopActiveRun();
}

void WorkspaceExecution::setLiveUpdates(bool on)
{
    const bool changed{on != liveEnabled};
    liveEnabled = on;
    if (!on)
    {
        pending.automatic = PendingRequests::Automatic::None;
        if (pending.manual && !job)
            pendingTimer.start(0); // a queued Run still starts after live updates are turned off
        else
            pendingTimer.stop();
    }
    else if (changed && !isRunning() && displayedReport.isEmpty())
        deferLiveRun();
    emit workspaceState.schedulingChanged();
}

void WorkspaceExecution::deferLiveRun()
{
    pending.automatic = PendingRequests::Automatic::Delayed;
    pendingTimer.start(pending.manual && !job ? 0 : 80);
}

bool WorkspaceExecution::runInvalidationInProgress() const
{
    return runInvalidationPending || announcingRunInvalidation;
}

void WorkspaceExecution::runPending()
{
    if (pending.automatic == PendingRequests::Automatic::Delayed)
        pending.automatic = PendingRequests::Automatic::Ready;
    if (job || runInvalidationInProgress())
        return;
    const bool manual{pending.manual};
    const bool automatic{pending.automatic == PendingRequests::Automatic::Ready};
    pending = {};
    const QPointer<QTimer> alive{&pendingTimer};
    if (manual || automatic)
        begin(manual ? RunMode::Manual : RunMode::Automatic);
    // The graph may have become one that cannot run while its run was waiting.
    if (alive && manual && !isRunning())
        emit workspaceState.runProgressChanged();
}

void WorkspaceExecution::resumePending()
{
    // Defer queued work until after the current completion callback has returned.
    if (!job && !runInvalidationInProgress() &&
        (pending.manual || pending.automatic == PendingRequests::Automatic::Ready))
        pendingTimer.start(0);
}

void WorkspaceExecution::start()
{
    // A direct invalidation receiver can pump events. Queue a new start until all receivers have
    // observed the cleared report.
    if (!isRunning() && runInvalidationInProgress())
    {
        pending.manual = true;
        if (isWaiting())
            emit workspaceState.runProgressChanged();
        return;
    }
    begin(RunMode::Manual);
}

void WorkspaceExecution::begin(RunMode mode)
{
    if (isRunning())
        return;
    const Object graphToRun{workspaceState.activeGraph()};
    const QStringList issues{validationIssues(graphToRun)};
    if (!issues.isEmpty())
    {
        if (mode == RunMode::Manual)
            workspaceState.showIssues(issues);
        return;
    }
    if (job)
    {
        requestStop();
        if (mode == RunMode::Automatic)
            pending.automatic = PendingRequests::Automatic::Ready;
        else
        {
            pending.manual = true;
            emit workspaceState.runProgressChanged();
        }
        return;
    }

    pendingTimer.stop(); // this run covers every request so far
    pending = {};
    const quint64 token{++generation};
    const auto stop{std::make_shared<std::atomic_bool>(false)};
    const auto workerCaches{std::make_shared<Caches>(caches)};
    auto watcher{new QFutureWatcher<Object>(&pendingTimer)};
    const Registry registrySnapshot{workspaceState.registry};
    const Object runContext{context};
    const ExecutionOptions options{settings};

    job = Job{stop, watcher};
    status = Status::Running;
    clearReport();
    const QPointer<QTimer> alive{&pendingTimer};
    workspaceState.notifyRunState();
    if (!alive)
        return;
    announceRunInvalidation();
    if (!alive)
        return;
    if (token != generation)
    {
        // A callback superseded the prepared run before its worker started.
        job.reset();
        watcher->deleteLater();
        resumePending();
        return;
    }

    connectJobCompletion(watcher, token, workerCaches);
    watcher->setFuture(QtConcurrent::run(
        [this, watcher, graphToRun, registrySnapshot, runContext, stop, token, workerCaches, options]
        {
            const ExecutionPlan plan{workerCaches->plans.prepare(graphToRun, registrySnapshot)};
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

void WorkspaceExecution::connectJobCompletion(QFutureWatcher<Object>* watcher, quint64 token,
                                              const std::shared_ptr<Caches>& workerCaches)
{
    QObject::connect(watcher, &QFutureWatcher<Object>::finished, watcher,
                     [this, token, workerCaches] { finish(token, *workerCaches); });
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
    workspaceState.notifyRunState();
    if (!alive)
        return;
    const auto issues = result.value("diagnostics").toArray();
    if (token == generation && !issues.isEmpty())
    {
        workspaceState.showIssue(issues.first().toString());
        if (!alive)
            return;
    }
    resumePending();
    if (token == generation)
        emit workspaceState.finished(result);
}

void WorkspaceExecution::publishProgress(quint64 token, const Object& snapshot)
{
    if (token != generation || !isRunning())
        return;
    displayedReport = snapshot;
    const QPointer<QTimer> alive{&pendingTimer};
    emit workspaceState.runProgressChanged();
    if (alive && token == generation && isRunning())
        emit workspaceState.progress(snapshot);
}

void WorkspaceExecution::requestStop()
{
    if (job)
        *job->stop = true;
}

void WorkspaceExecution::stopActiveRun()
{
    requestStop();
    if (status == Status::Running)
    {
        status = Status::Cancelling;
        workspaceState.notifyRunState();
    }
}

void WorkspaceExecution::cancel()
{
    // Not isWaiting(), which already ends when the previous run has stopped and this one is about to start.
    const bool waited{pending.manual && !isRunning()};
    pending = {};
    pendingTimer.stop();
    stopActiveRun();
    if (waited)
        emit workspaceState.runProgressChanged();
}
} // namespace smartflow
