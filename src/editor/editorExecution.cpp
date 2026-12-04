#include "editorExecution.h"
#include <smartflow/execution.h>
#include <smartflow/graph.h>
#include <QFutureWatcher>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>

namespace smartflow
{
ExecutionOptions Editor::State::boundedExecution(ExecutionOptions executionOptions)
{
    executionOptions.mode =
        executionOptions.mode == ExecutionOptions::Parallel ? ExecutionOptions::Parallel : ExecutionOptions::Sequential;
    executionOptions.maxThreads = qBound(1, executionOptions.maxThreads, 64);
    return executionOptions;
}

void Editor::State::setupLiveTimer()
{
    liveTimer = new QTimer(ui);
    liveTimer->setSingleShot(true);
    QObject::connect(liveTimer, &QTimer::timeout, ui, [this] { runLive(); });
}

void Editor::State::stopRuns()
{
    if (liveTimer)
        liveTimer->stop();
    ++generation;
    for (const auto& job : jobs)
        *job.stop = true;
    for (const auto& job : jobs)
        job.watcher->waitForFinished();
}

void Editor::State::invalidate()
{
    ++generation;
    for (auto job : jobs)
        *job.stop = true;
    running = false;
    cancelling = false;
    run = {};
    if (options.liveUpdates)
        scheduleLive();
}

// Changing how steps are scheduled cancels the current run. Live updates then run it again.
void Editor::State::setExecution(ExecutionOptions next)
{
    next = boundedExecution(next);
    bool changed{next.mode != options.execution.mode || next.maxThreads != options.execution.maxThreads};
    options.execution = next;
    syncScheduling();
    if (!changed || !running || cancelling)
        return;
    ui->cancel();
    if (options.liveUpdates)
        scheduleLive();
}

void Editor::State::setLive(bool on)
{
    bool changed{on != options.liveUpdates};
    options.liveUpdates = on;
    syncScheduling();
    if (!on)
    {
        livePending = false;
        if (manualPending && jobs.isEmpty())
            liveTimer->start(0); // a queued Run is not a live update and still starts
        else
            liveTimer->stop();
    }
    else if (changed && !running && run.isEmpty())
        scheduleLive();
}

// One run follows the last of several quick changes.
void Editor::State::scheduleLive()
{
    livePending = false;
    liveTimer->start(80);
}

// Starts the run the timer was waiting for: a queued Run, or a live update.
void Editor::State::runLive()
{
    if (!jobs.isEmpty())
    {
        livePending = options.liveUpdates; // a cancelled run is still ending; its completion starts this one
        return;
    }
    bool manual{manualPending};
    livePending = manualPending = false;
    if (manual || options.liveUpdates)
        begin(!manual);
}

void Editor::State::begin(bool automatic)
{
    if (running)
        return;
    auto graph{ui->graph()};
    auto issues{validate(graph, options.registry)};
    if (!issues.isEmpty())
    {
        if (!automatic)
            showIssue(issues.join("\n"));
        return;
    }
    if (!jobs.isEmpty())
    {
        // A superseded run is still ending. This one starts when it has, so two jobs never overlap.
        for (auto job : jobs)
            *job.stop = true;
        (automatic ? livePending : manualPending) = true;
        return;
    }
    // Give this run a generation token and a private cache before starting background work.
    liveTimer->stop(); // this run covers every change so far
    livePending = manualPending = false;
    auto token{++generation};
    auto stop{std::make_shared<std::atomic_bool>(false)};
    auto watcher{new QFutureWatcher<Object>(ui)};
    jobs.append({stop, watcher});
    running = true;
    run = {};
    refresh();
    auto localCache{std::make_shared<Cache>(cache)};
    QObject::connect(watcher, &QFutureWatcher<Object>::finished, ui,
                     [this, watcher, token, localCache]
                     {
                         jobs.removeIf([watcher](const Job& job) { return job.watcher == watcher; });
                         auto result{watcher->result()};
                         watcher->deleteLater();
                         // Keys are content hashes, so what a superseded or cancelled run completed stays valid.
                         for (auto i{localCache->cbegin()}; i != localCache->cend(); ++i)
                             cache.insert(i.key(), i.value());
                         while (cache.size() > 256)
                             cache.erase(cache.begin());
                         // A run that waited for this job starts from the event loop, after finished is delivered.
                         auto resume{[this]
                                     {
                                         if ((livePending || manualPending) && jobs.isEmpty() && !liveTimer->isActive())
                                             liveTimer->start(0);
                                     }};
                         if (token != generation)
                         {
                             resume();
                             return;
                         }
                         run = result;
                         running = false;
                         cancelling = false;
                         refresh();
                         if (!run["diagnostics"].toArray().isEmpty())
                             showIssue(run["diagnostics"].toArray().first().toString());
                         resume();
                         emit ui->finished(run);
                     });
    auto registry{options.registry};
    auto context{options.context};
    auto execution{options.execution};
    auto* receiver{ui};
    // Execute outside the UI thread and queue progress delivery back to the editor.
    watcher->setFuture(QtConcurrent::run(
        [this, receiver, graph, registry, context, stop, token, localCache, execution]
        {
            return execute(
                graph, registry, context, *stop,
                [this, receiver, token](const Object& snapshot)
                {
                    QMetaObject::invokeMethod(
                        receiver,
                        [this, token, snapshot]
                        {
                            if (token == generation && running)
                            {
                                run = snapshot;
                                refreshRun();
                                emit ui->progress(snapshot);
                            }
                        },
                        Qt::QueuedConnection);
                },
                localCache.get(), execution);
        }));
}

void Editor::State::cancelRun()
{
    manualPending = false;
    for (auto job : jobs)
        *job.stop = true;
    if (running)
    {
        cancelling = true;
        refresh();
    }
}
} // namespace smartflow
