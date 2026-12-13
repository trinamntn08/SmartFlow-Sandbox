#include "runWorkers.h"
#include <chrono>
#include <exception>
#include <utility>

namespace smartflow::detail
{
RunWorkers::RunWorkers(size_t count, bool parallel, const std::atomic_bool& stop, RunnerReport& report, Deliver deliver)
    : parallel{parallel}, stop{stop}, report{report}, deliver{std::move(deliver)},
      coordinator{std::this_thread::get_id()}, threads(count)
{
}

RunWorkers::~RunWorkers()
{
    // On exception, request cooperative cancellation before waiting for any worker.
    abandoned = true;
    for (int index{0}; index < int(threads.size()); ++index)
        join(index);
}

void RunWorkers::join(int index)
{
    std::unique_ptr<QThread>& thread{threads[index]};
    if (thread)
    {
        thread->wait();
        thread.reset();
    }
}

std::deque<RunEvent> RunWorkers::take()
{
    std::deque<RunEvent> events;
    std::unique_lock<std::mutex> lock{mutex};
    if (parallel)
        wake.wait_for(lock, std::chrono::milliseconds(25), [this] { return !queue.empty(); });
    events.swap(queue);
    return events;
}

void RunWorkers::post(const RunEvent& event)
{
    if (abandoned)
        return;
    if (!parallel && std::this_thread::get_id() == coordinator)
    {
        try
        {
            // The operation may have published from its own threads. Drain those events before completion.
            if (event.terminal())
                for (const RunEvent& earlier : take())
                    deliver(earlier);
            deliver(event);
        }
        catch (...)
        {
            // Delivery can run inside a noexcept operation. Propagate only after its invocation returns.
            deliveryFailure = std::current_exception();
            abandoned = true;
        }
        return;
    }
    {
        std::lock_guard<std::mutex> lock{mutex};
        queue.push_back(event);
    }
    wake.notify_one();
}

void RunWorkers::start(int index, const CompiledStep& step, const Object& inputs, const Object& context, int demand)
{
    Invocation call{inputs,
                    step.params,
                    context,
                    [this] { return stop.load() || abandoned.load(); },
                    [this, index](QJsonValue partial) {
                        post({index, RunEvent::Preview, partial, {}, 0});
                    },
                    [this, index](double fraction) {
                        post({index, RunEvent::Progress, {}, {}, fraction});
                    },
                    demand};
    auto work{
        [this, index, call, invoke = step.registration.implementation->invoke]
        {
            try
            {
                QJsonValue value{invoke(call)};
                post({index, RunEvent::Done, value, {}, report.elapsedMs()});
            }
            catch (const std::exception& error)
            {
                post({index, RunEvent::Failed, {}, QString::fromUtf8(error.what()), report.elapsedMs()});
            }
            catch (...)
            {
                post({index, RunEvent::Failed, {}, "The operation failed with an unknown error.", report.elapsedMs()});
            }
        }};
    if (parallel)
    {
        threads[index].reset(QThread::create(work));
        threads[index]->start();
    }
    else
    {
        report.publish();
        work();
        if (deliveryFailure)
            std::rethrow_exception(deliveryFailure);
        report.publish();
    }
}
} // namespace smartflow::detail
