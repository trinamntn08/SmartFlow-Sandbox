#pragma once
#include "executionPlan.h"
#include "resultCache.h"
#include <QHash>
#include <QSet>
#include <QThread>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace smartflow::detail
{
/// @brief One coordinator's mutable state. Worker threads only post events and poll cancellation.
class RunSession
{
  public:
    RunSession(const std::vector<CompiledStep>& steps, const Registry& registry, const Object& context,
               const std::atomic_bool& stop, RunnerReport& report, Cache* cache, ExecutionOptions options);
    ~RunSession();
    Object run();

  private:
    struct Slot
    {
        enum State
        {
            Waiting,
            Ready,
            Running,
            Settled,
            Failed,
            Skipped,
            Cancelled
        };

        Slot(const CompiledStep& description, int budget)
            : step{description}, pending{static_cast<int>(step.producers.size())}, demand{step.policy.threads(budget)}
        {
        }

        const CompiledStep& step;
        int pending;
        int demand;
        State state{Waiting};
        QByteArray key;
        std::unique_ptr<QThread> thread;
    };

    struct Event
    {
        enum Kind
        {
            Preview,
            Progress,
            Done,
            Failed
        };

        int node;
        Kind kind;
        QJsonValue value;
        QString reason;
        double number{0}; // a fraction for Progress, a finish time for Done and Failed
    };

    void makeReady(Slot& slot);
    bool allowed(const Slot& slot) const;
    bool fits(const Slot& slot) const;
    void release(Slot& slot);
    Object available(const QString& id) const;
    void previewDependents(const QString& producer);
    void finish(Slot& slot, bool ok, QJsonValue value, QString reason, double at,
                std::optional<Object> cachedPorts = std::nullopt);
    bool handle(const Event& event);
    void post(const Event& event);
    void start(int index, const Object& inputs);

    const Registry& registry;
    const Object& context;
    const std::atomic_bool& stop;
    RunnerReport& report;
    ResultCache results;
    const bool parallel;
    const int budget;
    const std::thread::id coordinator;
    std::vector<Slot> states;

    int running{0};
    int reserved{0};
    int guarded{0};
    QSet<QString> held;
    QHash<QString, Object> provisional; // values published by running steps
    QHash<QString, Object> derived;     // previews of later steps

    std::mutex mutex;
    std::condition_variable wake;
    std::deque<Event> queue;
    std::atomic_bool abandoned{false};
};
} // namespace smartflow::detail
