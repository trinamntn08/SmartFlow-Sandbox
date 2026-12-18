#pragma once
#include <smartflow/runner.h>
#include <QTimer>
#include <memory>
#include <optional>

QT_BEGIN_NAMESPACE
template <typename T> class QFutureWatcher;
QT_END_NAMESPACE

namespace smartflow
{
struct WorkspaceState;

/// @brief Schedules runs, handles cancellation, and reports progress.
class WorkspaceExecution
{
  public:
    WorkspaceExecution(WorkspaceState& workspaceState, Object context, ExecutionOptions options, bool liveUpdates);
    ~WorkspaceExecution();

    QString graphValidationError(const Object& graph);
    const Object& report() const;
    ExecutionOptions options() const;
    bool liveUpdates() const;
    bool isRunning() const;
    bool isCancelling() const;

    void startInitialLiveRun();
    void invalidate(bool replacingGraph = false);
    void announceRunInvalidation();
    void setInputContext(Object next);
    void setExecution(ExecutionOptions);
    void setLive(bool);
    void start();
    void cancelRun();

  private:
    enum class RunTrigger
    {
        Manual,
        Automatic
    };

    enum class Status
    {
        Idle,
        Running,
        Cancelling
    };

    struct Caches
    {
        ExecutionPlanCache plans;
        Cache results;
    };

    struct Job
    {
        std::shared_ptr<std::atomic_bool> stop;
        QFutureWatcher<Object>* watcher;
    };

    struct PendingRequests
    {
        enum class Automatic
        {
            None,
            Delayed,
            Ready
        };
        Automatic automatic{Automatic::None};
        bool manual{false};
    };

    static ExecutionOptions boundedExecution(ExecutionOptions);
    void connectPendingTimer();
    void connectJobCompletion(QFutureWatcher<Object>* watcher, quint64 token,
                              const std::shared_ptr<Caches>& workerCaches);
    bool runInvalidationInProgress() const;
    void deferLiveRun();
    void runPending();
    void resumePending();
    void begin(RunTrigger trigger);
    void finish(quint64 token, Caches& completedCaches);
    void publishProgress(quint64 token, const Object& snapshot);
    void clearReport();
    void requestStop();
    void stopActiveRun();

    struct GraphValidation
    {
        Object graph;
        QString message;
    };

    WorkspaceState& workspaceState;
    Object context;
    ExecutionOptions settings;
    bool liveEnabled;
    Object displayedReport;
    bool runInvalidationPending{false};
    bool announcingRunInvalidation{false};
    Status status{Status::Idle};
    std::optional<GraphValidation> validated;
    Caches caches;
    std::optional<Job> job;
    quint64 generation{0};
    PendingRequests pending;
    // The timer also owns each job's watcher and the event context for that job's callbacks.
    QTimer pendingTimer;
};
} // namespace smartflow
