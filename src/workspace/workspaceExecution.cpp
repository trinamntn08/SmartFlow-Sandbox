#include "workspaceExecution.h"
#include "workspaceState.h"
#include <smartflow/runner.h>
#include <smartflow/graphData.h>
#include <smartflow/validation.h>
#include <QFutureWatcher>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>
#include <utility>

namespace smartflow
{
WorkspaceExecution::WorkspaceExecution(WorkspaceState& workspaceState) : workspaceState(workspaceState) {}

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

void WorkspaceExecution::setupLiveTimer()
{
    workspaceState.runState.liveTimer = new QTimer(workspaceState.ui);
    workspaceState.runState.liveTimer->setSingleShot(true);
    QObject::connect(workspaceState.runState.liveTimer, &QTimer::timeout, workspaceState.ui, [this] { runLive(); });
}

void WorkspaceExecution::stopRuns()
{
    if (workspaceState.runState.liveTimer)
        workspaceState.runState.liveTimer->stop();
    ++workspaceState.runState.generation;
    for (const WorkspaceState::RunState::Job& job : workspaceState.runState.jobs)
        *job.stop = true;
    for (const WorkspaceState::RunState::Job& job : workspaceState.runState.jobs)
        job.watcher->waitForFinished();
}

void WorkspaceExecution::invalidate()
{
    ++workspaceState.runState.generation;
    for (WorkspaceState::RunState::Job job : workspaceState.runState.jobs)
        *job.stop = true;
    workspaceState.runState.running = false;
    workspaceState.runState.cancelling = false;
    workspaceState.runState.report = {};
    if (workspaceState.runState.liveUpdates)
        scheduleLive();
}

// Changing how steps are scheduled cancels the current run. Live updates then run it again.
void WorkspaceExecution::setExecution(ExecutionOptions next)
{
    next = boundedExecution(next);
    bool changed{next.mode != workspaceState.runState.execution.mode ||
                 next.maxThreads != workspaceState.runState.execution.maxThreads};
    workspaceState.runState.execution = next;
    workspaceState.view->syncScheduling();
    if (!changed || !workspaceState.runState.running || workspaceState.runState.cancelling)
        return;
    workspaceState.ui->cancel();
    if (workspaceState.runState.liveUpdates)
        scheduleLive();
}

void WorkspaceExecution::setLive(bool on)
{
    bool changed{on != workspaceState.runState.liveUpdates};
    workspaceState.runState.liveUpdates = on;
    workspaceState.view->syncScheduling();
    if (!on)
    {
        workspaceState.runState.livePending = false;
        if (workspaceState.runState.manualPending && workspaceState.runState.jobs.isEmpty())
            workspaceState.runState.liveTimer->start(0); // a queued Run is not a live update and still starts
        else
            workspaceState.runState.liveTimer->stop();
    }
    else if (changed && !workspaceState.runState.running && workspaceState.runState.report.isEmpty())
        scheduleLive();
}

// One run follows the last of several quick changes.
void WorkspaceExecution::scheduleLive()
{
    workspaceState.runState.livePending = false;
    workspaceState.runState.liveTimer->start(80);
}

// Starts the run the timer was waiting for: a queued Run, or a live update.
void WorkspaceExecution::runLive()
{
    if (!workspaceState.runState.jobs.isEmpty())
    {
        workspaceState.runState.livePending =
            workspaceState.runState.liveUpdates; // a cancelled run is still ending; its completion starts this one
        return;
    }
    bool manual{workspaceState.runState.manualPending};
    workspaceState.runState.livePending = workspaceState.runState.manualPending = false;
    if (manual || workspaceState.runState.liveUpdates)
        begin(!manual);
}

void WorkspaceExecution::begin(bool automatic)
{
    if (workspaceState.runState.running)
        return;
    Object graph{workspaceState.ui->graph()};
    const QString issue{validationMessage(graph)};
    if (!issue.isEmpty())
    {
        if (!automatic)
            workspaceState.showIssue(issue);
        return;
    }
    if (!workspaceState.runState.jobs.isEmpty())
    {
        // A superseded run is still ending. This one starts when it has, so two jobs never overlap.
        for (WorkspaceState::RunState::Job job : workspaceState.runState.jobs)
            *job.stop = true;
        if (automatic)
            workspaceState.runState.livePending = true;
        else
            workspaceState.runState.manualPending = true;
        return;
    }
    // Give this run a generation token and private caches before starting background work.
    workspaceState.runState.liveTimer->stop(); // this run covers every change so far
    workspaceState.runState.livePending = workspaceState.runState.manualPending = false;
    quint64 token{++workspaceState.runState.generation};
    std::shared_ptr<std::atomic_bool> stop{std::make_shared<std::atomic_bool>(false)};
    QFutureWatcher<Object>* watcher{new QFutureWatcher<Object>(workspaceState.ui)};
    workspaceState.runState.jobs.append({stop, watcher});
    workspaceState.runState.running = true;
    workspaceState.runState.report = {};
    workspaceState.view->refresh();
    auto caches{std::make_shared<WorkspaceState::RunState::Caches>(workspaceState.runState.caches)};
    QObject::connect(
        watcher, &QFutureWatcher<Object>::finished, workspaceState.ui,
        [this, watcher, token, caches]
        {
            workspaceState.runState.jobs.removeIf([watcher](const WorkspaceState::RunState::Job& job)
                                                  { return job.watcher == watcher; });
            Object result{watcher->result()};
            watcher->deleteLater();
            // Jobs run one at a time. Even a superseded job can leave a reusable plan, settled
            // results and evictions. The next worker checks its graph before using the plan.
            workspaceState.runState.caches = std::move(*caches);
            // A run that waited for this job starts from the event loop, after finished is delivered.
            auto resume{[this]
                        {
                            if ((workspaceState.runState.livePending || workspaceState.runState.manualPending) &&
                                workspaceState.runState.jobs.isEmpty() &&
                                !workspaceState.runState.liveTimer->isActive())
                                workspaceState.runState.liveTimer->start(0);
                        }};
            if (token != workspaceState.runState.generation)
            {
                resume();
                return;
            }
            workspaceState.runState.report = result;
            workspaceState.runState.running = false;
            workspaceState.runState.cancelling = false;
            workspaceState.view->refresh();
            if (!workspaceState.runState.report["diagnostics"].toArray().isEmpty())
                workspaceState.showIssue(workspaceState.runState.report["diagnostics"].toArray().first().toString());
            resume();
            emit workspaceState.ui->finished(workspaceState.runState.report);
        });
    const Registry registrySnapshot{workspaceState.registry};
    const Object context{workspaceState.runState.context};
    const ExecutionOptions execution{workspaceState.runState.execution};
    WorkflowWorkspaceWidget* receiver{workspaceState.ui};
    // Execute outside the UI thread and queue progress delivery back to the editor.
    watcher->setFuture(QtConcurrent::run(
        [this, receiver, graph, registrySnapshot, context, stop, token, caches, execution]
        {
            const ExecutionPlan plan{caches->plans.prepare(graph, registrySnapshot)};
            return plan.run(
                context, *stop,
                [this, receiver, token](const Object& snapshot)
                {
                    QMetaObject::invokeMethod(
                        receiver,
                        [this, token, snapshot]
                        {
                            if (token == workspaceState.runState.generation && workspaceState.runState.running)
                            {
                                workspaceState.runState.report = snapshot;
                                workspaceState.view->refreshRun();
                                emit workspaceState.ui->progress(snapshot);
                            }
                        },
                        Qt::QueuedConnection);
                },
                &caches->results, execution);
        }));
}

void WorkspaceExecution::cancelRun()
{
    workspaceState.runState.manualPending = false;
    for (WorkspaceState::RunState::Job job : workspaceState.runState.jobs)
        *job.stop = true;
    if (workspaceState.runState.running)
    {
        workspaceState.runState.cancelling = true;
        workspaceState.view->refresh();
    }
}
} // namespace smartflow
