#pragma once
#include "executionPlan.h"
#include <QThread>
#include <condition_variable>
#include <deque>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace smartflow::detail
{
struct RunEvent
{
    enum Kind
    {
        Preview,
        Progress,
        Done,
        Failed
    };

    int step; // index in the plan
    Kind kind;
    QJsonValue value;
    QString reason;
    double progressOrTime{0}; // a fraction for Progress, a finish time for Done and Failed

    bool terminal() const
    {
        return kind == Done || kind == Failed;
    }
};

/// @brief Owns operation threads, cancellation and event delivery until every worker has exited.
class RunWorkers
{
  public:
    using Deliver = std::function<void(const RunEvent&)>;
    RunWorkers(size_t count, bool parallel, const std::atomic_bool& stop, RunnerReport& report, Deliver deliver);
    ~RunWorkers();

    void start(int index, const CompiledStep& step, const Object& inputs, const Object& context, int demand);
    void join(int index);
    std::deque<RunEvent> take();

  private:
    void post(const RunEvent& event);
    const bool parallel;
    const std::atomic_bool& stop;
    RunnerReport& report;
    const Deliver deliver;
    const std::thread::id coordinator;
    std::exception_ptr deliveryFailure; // only used by inline delivery on the coordinator
    std::atomic_bool abandoned{false};
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<RunEvent> queue;
    std::vector<std::unique_ptr<QThread>> threads;
};
} // namespace smartflow::detail
