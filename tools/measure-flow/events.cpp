#include <smartflow/flow.h>
#include <QCoreApplication>
#include <QDebug>
#include <QSemaphore>
#include <Windows.h>
#include <Psapi.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <thread>
#include <vector>

using namespace smartflow;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

struct Workload
{
    const char* name;
    int branches;
    int length;
    int previews;
    int slowObserverMs;
    bool helper;
    bool component;
};

struct Counters
{
    explicit Counters(int branches) : lastSequence(branches, -1) {}

    void post()
    {
        // The outstanding count includes events being delivered to the downstream preview callback.
        const int outstanding{posted.fetch_add(1) + 1 - handled.load()};
        int peak{peakOutstanding.load()};
        while (peak < outstanding && !peakOutstanding.compare_exchange_weak(peak, outstanding))
        {
        }
    }

    void observe(const Object& partial)
    {
        const int branch{partial.value("branch").toInt(-1)};
        const int sequence{partial.value("sequence").toInt(-1)};
        if (branch < 0 || branch >= static_cast<int>(lastSequence.size()))
            ordered = false;
        else
        {
            ordered &= sequence == lastSequence[branch] + 1;
            lastSequence[branch] = sequence;
        }
        ++handled;
    }

    std::vector<int> lastSequence;
    std::atomic_int posted{0};
    std::atomic_int handled{0};
    std::atomic_int peakOutstanding{0};
    bool ordered{true};
};

static void require(bool condition, const char* reason)
{
    if (!condition)
        throw std::runtime_error(reason);
}

static double milliseconds(Clock::duration elapsed)
{
    return std::chrono::duration<double, std::milli>(elapsed).count();
}

static size_t workingSetKiB()
{
    PROCESS_MEMORY_COUNTERS counters{};
    counters.cb = sizeof(counters);
    return GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)) ? counters.WorkingSetSize / 1024 : 0;
}

static Object descriptor(const QString& id, const Object& inputs)
{
    Object stepType{ref(id)};
    stepType["inputs"] = inputs;
    stepType["output"] = Object{{"port", "value"}, {"schema", "probe@1"}};
    return stepType;
}

static Object algorithm(const QString& id)
{
    Object implementation{ref(id)};
    implementation["execution"] = Object{{"reentrant", true}};
    return implementation;
}

static Registry makeRegistry(const Workload& workload, Counters*& counters)
{
    const auto source{[&](const Invocation& invocation) -> QJsonValue
                      {
                          const int branch{invocation.params.value("branch").toInt()};
                          const auto produce{
                              [&]
                              {
                                  invocation.progress(0.25);
                                  for (int sequence{0}; sequence < workload.previews; ++sequence)
                                  {
                                      if (invocation.cancelled())
                                          return;
                                      counters->post();
                                      invocation.publish(Object{{"branch", branch}, {"sequence", sequence}});
                                  }
                                  invocation.progress(0.75);
                              }};
                          if (workload.helper)
                          {
                              std::thread helper{produce};
                              helper.join();
                          }
                          else
                              produce();
                          return 7 + branch;
                      }};
    const auto relay{[](const Invocation& invocation) { return invocation.inputs.value("source"); }};
    const auto preview{[&](const Invocation& invocation) -> QJsonValue
                       {
                           const Object partial{invocation.inputs.value("source").toObject()};
                           counters->observe(partial);
                           return partial;
                       }};
    Object producerAlgorithm{algorithm("burst")};
    producerAlgorithm["parameters"] = Object{{"branch", Object{{"default", 0}}}};
    Object observeAlgorithm{algorithm("observe")};
    observeAlgorithm["parameters"] = Object{{"position", Object{{"default", 0}}}};
    Object settleAlgorithm{observeAlgorithm};
    settleAlgorithm["id"] = "settle";
    Registry registry;
    registry.add({descriptor("producer", {}), {{producerAlgorithm, source}}});
    registry.add(
        {descriptor("relay", {{"source", "probe@1"}}), {{observeAlgorithm, relay, preview}, {settleAlgorithm, relay}}});
    return registry;
}

static Object makeGraph(const Workload& workload, const Registry& registry)
{
    Array nodes;
    Array edges;
    Array outputs;
    QStringList selected;
    for (int branch{0}; branch < workload.branches; ++branch)
    {
        QString previous;
        for (int position{0}; position < workload.length; ++position)
        {
            const QString id{QString("b%1n%2").arg(branch).arg(position)};
            selected << id;
            const QString stepType{position ? "relay" : "producer"};
            const QString implementation{position > 1 ? "settle" : position ? "observe" : "burst"};
            const Object params{position ? Object{{"position", position}} : Object{{"branch", branch}}};
            nodes.append(Object{
                {"id", id}, {"stepType", ref(stepType)}, {"algorithm", ref(implementation)}, {"params", params}});
            if (position)
                edges.append(Object{{"from", endpoint(previous, "value")}, {"to", endpoint(id, "source")}});
            previous = id;
        }
        outputs.append(Object{{"node", previous}, {"port", "value"}, {"id", QString("result%1").arg(branch)}});
    }
    const Object graph{{"id", "event-backlog"}, {"schemaVersion", 2}, {"nodes", nodes}, {"edges", edges}};
    if (!workload.component)
        return graph;
    const Object definition{
        makeComponent(graph, registry, selected, "burst-group", "Scoped burst", {{"outputs", outputs}})};
    return collapsed(graph, selected, definition, "scope");
}

static void checkBoundaries(ExecutionOptions options)
{
    const Object node{{"id", "step"}, {"stepType", ref("step")}, {"algorithm", ref("publish")}, {"params", Object{}}};
    const Object graph{{"id", "boundaries"}, {"schemaVersion", 2}, {"nodes", Array{node}}, {"edges", Array{}}};
    const char* mode{options.mode == ExecutionOptions::Parallel ? "parallel" : "sequential"};
    for (const QString scenario : {QString("withdraw"), QString("cancel"), QString("observer-error")})
    {
        QSemaphore previewSeen;
        QSemaphore withdrawalSeen;
        std::atomic_bool callbackStopped{false};
        const auto operation{[&](const Invocation& invocation) -> QJsonValue
                             {
                                 invocation.progress(0.25);
                                 invocation.publish(1);
                                 if (scenario != "withdraw")
                                 {
                                     const Clock::time_point deadline{Clock::now() + 2s};
                                     while (!invocation.cancelled() && Clock::now() < deadline)
                                         std::this_thread::sleep_for(1ms);
                                     callbackStopped = invocation.cancelled();
                                     return {};
                                 }
                                 require(previewSeen.tryAcquire(1, 2000), "first preview did not publish");
                                 invocation.publish(QJsonValue::Undefined);
                                 require(withdrawalSeen.tryAcquire(1, 2000), "preview withdrawal did not publish");
                                 invocation.progress(0.75);
                                 return 7;
                             }};
        Registry registry;
        registry.add({descriptor("step", {}), {{algorithm("publish"), operation}}});
        std::atomic_bool stop{false};
        Clock::time_point stopped;
        int state{0};
        std::vector<double> fractions;
        const auto update{[&](const Object& snapshot)
                          {
                              const auto report{snapshot.value("nodes").toObject().value("step").toObject()};
                              if (report.value("status") != "running")
                                  return;
                              const double fraction{report.value("fraction").toDouble()};
                              if (fractions.empty() || fractions.back() != fraction)
                                  fractions.push_back(fraction);
                              if (!state && report.value("preview") == 1)
                              {
                                  state = 1;
                                  if (scenario == "observer-error")
                                      throw std::runtime_error("intentional observer failure");
                                  if (scenario == "cancel")
                                  {
                                      stopped = Clock::now();
                                      stop = true;
                                  }
                                  else
                                      previewSeen.release();
                              }
                              else if (state == 1 && scenario == "withdraw" && !report.contains("preview"))
                              {
                                  state = 2;
                                  withdrawalSeen.release();
                              }
                          }};
        try
        {
            const Object result{execute(graph, registry, {}, stop, update, nullptr, options)};
            require(scenario != "observer-error", "observer exception did not propagate");
            if (scenario == "cancel")
            {
                require(result.value("phase") == "cancelled" && stop && callbackStopped,
                        "cancel did not retire the running step");
                std::fprintf(stderr, "%s cancel-to-return: %.4f ms\n", mode, milliseconds(Clock::now() - stopped));
            }
            else
            {
                require(result.value("phase") == "complete" && result.value("outputs").toObject().value("step") == 7,
                        "withdrawal disturbed terminal value");
                require(state == 2 && std::is_sorted(fractions.begin(), fractions.end()) &&
                            std::find(fractions.begin(), fractions.end(), 0.25) != fractions.end() &&
                            std::find(fractions.begin(), fractions.end(), 0.75) != fractions.end(),
                        "progress or preview withdrawal observation out of order");
            }
        }
        catch (const std::runtime_error& error)
        {
            if (scenario != "observer-error" || QString::fromUtf8(error.what()) != "intentional observer failure")
                throw;
            require(state == 1 && callbackStopped, "observer failure returned before all workers stopped");
        }
    }
}

static void measure(const Workload& workload, ExecutionOptions options, int samples, bool warm)
{
    // Keep one compiled plan per series and reset the counters for each invocation.
    Counters* active{nullptr};
    const Registry registry{makeRegistry(workload, active)};
    const Object graph{makeGraph(workload, registry)};
    const ExecutionPlan plan{graph, registry};
    require(plan.diagnostics().isEmpty(), "invalid workload graph");
    const std::atomic_bool stop{false};
    Cache cache;
    for (int sample{0}; sample <= samples; ++sample)
    {
        if (!warm)
            cache.clear();
        Counters counters{workload.branches};
        active = &counters;
        const bool reused{warm && sample > 0};
        const Clock::time_point started{Clock::now()};
        int callbacks{0};
        size_t peakWorkingSet{workingSetKiB()};
        double observerTotal{0};
        double observerMax{0};
        const Object result{plan.run(
            {}, stop,
            [&](const Object&)
            {
                const Clock::time_point callbackStarted{Clock::now()};
                ++callbacks;
                peakWorkingSet = std::max(peakWorkingSet, workingSetKiB());
                if (workload.slowObserverMs)
                    std::this_thread::sleep_for(std::chrono::milliseconds(workload.slowObserverMs));
                const double elapsed{milliseconds(Clock::now() - callbackStarted)};
                observerTotal += elapsed;
                observerMax = std::max(observerMax, elapsed);
            },
            &cache, options)};
        const double total{milliseconds(Clock::now() - started)};
        if (result.value("phase") != "complete")
            qCritical() << result.value("diagnostics");
        require(result.value("phase") == "complete", "burst did not complete");
        require(result.value("completed") == workload.branches * workload.length, "missing terminal steps");
        const int expected{reused ? 0 : workload.branches * workload.previews};
        require(counters.ordered && counters.posted == expected && counters.handled == expected,
                "provisional deliveries missing or out of order");
        const Object reports{result.value("nodes").toObject()};
        const Object values{result.value("outputs").toObject()};
        for (int branch{0}; branch < workload.branches; ++branch)
        {
            const QString prefix{workload.component ? "scope." : ""};
            const QString terminal{prefix + QString("b%1n%2").arg(branch).arg(workload.length - 1)};
            require(values.value(terminal) == 7 + branch, "wrong settled value");
            const auto report{reports.value(terminal).toObject()};
            require(report.value("status") == (reused ? "reused" : "complete") && !report.contains("preview"),
                    "provisional value remained after terminal report");
        }
        if (sample)
            std::printf("%s,%s,%s,%d,%.4f,%d,%d,%.4f,%.4f,%zu\n", workload.name,
                        options.mode == ExecutionOptions::Parallel ? "parallel" : "sequential", warm ? "warm" : "cold",
                        sample, total, counters.peakOutstanding.load(), callbacks, observerTotal, observerMax,
                        peakWorkingSet);
    }
}

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    const int samples{app.arguments().value(1, "7").toInt()};
    try
    {
        require(samples > 0, "provide a positive sample count");
        for (const ExecutionOptions details : {ExecutionOptions{}, ExecutionOptions{ExecutionOptions::Parallel, 4}})
            for (int sample{0}; sample < samples; ++sample)
                checkBoundaries(details);
        std::puts("workload,mode,cache,sample,total_ms,peak_outstanding,observer_calls,observer_total_ms,"
                  "observer_max_ms,observed_peak_working_set_kib");
        for (const Workload workload :
             {Workload{"direct", 2, 2, 32, 0, false, false}, Workload{"helper-burst", 2, 2, 256, 0, true, false},
              Workload{"slow-observer", 2, 2, 160, 1, true, false}, Workload{"scoped-burst", 4, 8, 128, 0, true, true}})
            for (const ExecutionOptions details : {ExecutionOptions{}, ExecutionOptions{ExecutionOptions::Parallel, 4}})
                for (bool warm : {false, true})
                    measure(workload, details, samples, warm);
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
