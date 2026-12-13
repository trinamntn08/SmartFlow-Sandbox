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

    QString validationMessage(const Object& graph);
    const Object& report() const;
    ExecutionOptions options() const;
    bool liveUpdates() const;
    bool isRunning() const;
    bool isCancelling() const;

    void startInitialLiveRun();
    void invalidate(bool replacingGraph = false);
    void setInputContext(Object next);
    void setExecution(ExecutionOptions);
    void setLive(bool);
    void start();
    void cancelRun();

  private:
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

    static ExecutionOptions boundedExecution(ExecutionOptions);
    void deferLiveRun();
    void runPending();
    void resumePending();
    void begin(bool automatic);
    void finish(quint64 token, Caches& completedCaches);
    void publishProgress(quint64 token, const Object& snapshot);
    void requestStop();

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
    Status status{Status::Idle};
    std::optional<GraphValidation> validated;
    Caches caches;
    std::optional<Job> job;
    quint64 generation{0};
    bool livePending{false};
    bool manualPending{false};
    // The timer also owns each job's watcher and the event context for that job's callbacks.
    QTimer pendingTimer;
};
} // namespace smartflow
