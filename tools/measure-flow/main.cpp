#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <smartflow/project.h>
#include <smartflow/runner.h>
#include <smartflow/stepRegistry.h>
#include <smartflow/validation.h>
#include <smartflow/workspaceData.h>
#include <QCoreApplication>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <limits>
#include <stdexcept>

using namespace smartflow;
using Clock = std::chrono::steady_clock;

struct Calls
{
    static constexpr long long noCall{std::numeric_limits<long long>::max()};
    std::atomic_int count{0};
    std::atomic<long long> firstNs{noCall};
    Clock::time_point start;

    void record()
    {
        const long long entryNs{std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count()};
        long long previous{firstNs.load(std::memory_order_relaxed)};
        while (entryNs < previous && !firstNs.compare_exchange_weak(previous, entryNs, std::memory_order_relaxed))
        {
        }
        count.fetch_add(1, std::memory_order_relaxed);
    }
};

static void require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

static double milliseconds(Clock::duration duration)
{
    return std::chrono::duration<double, std::milli>(duration).count();
}

static Object stepType(const QString& id, const Object& inputs)
{
    Object descriptor{ref(id)};
    descriptor["inputs"] = inputs;
    descriptor["output"] = Object{{"port", "number"}, {"schema", "number@1"}};
    return descriptor;
}

static Object algorithm(const QString& id, const QString& parameter, int value)
{
    Object descriptor{ref(id)};
    descriptor["parameters"] = Object{{parameter, Object{{"default", value}}}};
    descriptor["execution"] = Object{{"reentrant", true}};
    return descriptor;
}

static Registry makeRegistry(Calls& calls)
{
    const auto source{[&](const Invocation& invocation)
                      {
                          calls.record();
                          return invocation.params.value("value");
                      }};
    const auto scale{[&](const Invocation& invocation)
                     {
                         calls.record();
                         return invocation.inputs.value("number").toDouble() *
                                invocation.params.value("factor").toDouble();
                     }};
    Registry registry;
    registry.add({stepType("number.source", {}), {{algorithm("constant", "value", 7), source}}});
    registry.add(
        {stepType("number.scale", {{"number", "number@1"}}),
         {{algorithm("multiply-native", "factor", 3), scale}, {algorithm("multiply-python", "factor", 3), scale}}});
    return registry;
}

static Object makeGraph(int branches, int length)
{
    Array nodes;
    Array edges;
    for (int branch{0}; branch < branches; ++branch)
    {
        QString previous;
        for (int position{0}; position < length; ++position)
        {
            const QString id{QString("b%1-n%2").arg(branch).arg(position)};
            if (previous.isEmpty())
                nodes.append(Object{{"id", id},
                                    {"stepType", ref("number.source")},
                                    {"algorithm", ref("constant")},
                                    {"params", Object{{"value", branch + 7}}}});
            else
            {
                nodes.append(Object{{"id", id},
                                    {"stepType", ref("number.scale")},
                                    {"algorithm", ref("multiply-native")},
                                    {"params", Object{{"factor", 2}}}});
                edges.append(Object{{"from", endpoint(previous, "number")}, {"to", endpoint(id, "number")}});
            }
            previous = id;
        }
    }
    return {{"schemaVersion", 2}, {"id", "measure-flow"}, {"nodes", nodes}, {"edges", edges}};
}

static void measureValidation(const Registry& registry, int length)
{
    const Object graph{makeGraph(1, length)};
    require(validate(graph, registry).isEmpty(), "validation warm-up failed");
    for (int sample{1}; sample <= 3; ++sample)
    {
        const Clock::time_point started{Clock::now()};
        for (int iteration{0}; iteration < 20; ++iteration)
            require(validate(graph, registry).isEmpty(), "timed validation failed");
        const double mean{milliseconds(Clock::now() - started) / 20};
        std::printf("validation,%d,%d,20,%.6f\n", length, sample, mean);
    }
}

template <typename Run>
static void measureRuns(const char* kind, const char* workload, const Array& scheduled, Calls& calls,
                        ExecutionOptions options, const QString& terminal, int expectedValue, int stepCount, bool reuse,
                        Run run)
{
    const std::atomic_bool stop{false};
    Cache cache;
    for (int sample{0}; sample <= 5; ++sample)
    {
        if (!reuse)
            cache.clear();
        calls.count = 0;
        calls.firstNs = Calls::noCall;
        double firstObserverMs{-1};
        calls.start = Clock::now();
        const Object report{run(
            stop,
            [&](const Object&)
            {
                if (firstObserverMs < 0)
                    firstObserverMs = milliseconds(Clock::now() - calls.start);
            },
            &cache)};
        const double totalMs{milliseconds(Clock::now() - calls.start)};
        const long long firstNs{calls.firstNs.load()};

        int hits{0};
        const Object reports{report["nodes"].toObject()};
        for (const QJsonValue step : scheduled)
            if (reports[step.toObject()["id"].toString()].toObject()["status"] == "reused")
                ++hits;
        require(report["phase"] == "complete" && report["total"] == stepCount &&
                    report["outputs"].toObject()[terminal] == expectedValue,
                "unexpected execution result");
        require(calls.count == (reuse && sample > 0 ? 0 : stepCount), "unexpected operation count");
        require(hits == (reuse && sample > 0 ? stepCount : 0), "unexpected cache count");
        require(firstObserverMs >= 0, "observer did not run");
        if (sample == 0)
            continue;

        const char* mode{options.mode == ExecutionOptions::Parallel ? "parallel" : "sequential"};
        const char* cacheMode{reuse ? "primed" : "empty"};
        std::printf("%s,%s,%s,%d,%s,%d,%.6f,", kind, workload, mode, options.maxThreads, cacheMode, sample,
                    firstObserverMs);
        if (firstNs == Calls::noCall)
            std::printf(",,");
        else
        {
            const double firstCallbackMs{firstNs / 1e6};
            std::printf("%.6f,%.6f,", firstCallbackMs, firstCallbackMs - firstObserverMs);
        }
        std::printf("%.6f,%d,%d\n", totalMs, hits, calls.count.load());
    }
}

static void measureExecution(const char* workload, const Object& graph, const Registry& registry, Calls& calls,
                             ExecutionOptions options, const QString& terminal, int expectedValue, int stepCount,
                             bool reuse)
{
    const Array scheduled{flattened(graph)["graph"].toObject()["nodes"].toArray()};
    measureRuns("execute", workload, scheduled, calls, options, terminal, expectedValue, stepCount, reuse,
                [&](const std::atomic_bool& stop, const Observer& observer, Cache* cache)
                { return execute(graph, registry, {}, stop, observer, cache, options); });
#ifdef MEASURE_PLANS
    const ExecutionPlan plan{graph, registry};
    measureRuns("plan", workload, scheduled, calls, options, terminal, expectedValue, stepCount, reuse,
                [&](const std::atomic_bool& stop, const Observer& observer, Cache* cache)
                { return plan.run({}, stop, observer, cache, options); });
#endif
}

int main(int argc, char** argv)
{
    const QCoreApplication app{argc, argv};
    try
    {
        require(app.arguments().size() == 2, "pass the installed examples/component.project.json path");
        Calls calls;
        const Registry registry{makeRegistry(calls)};
        std::printf("# kind,nodes,sample,repetitions,mean_ms\n");
        for (int length : {2, 32, 64})
            measureValidation(registry, length);

        const Object project{readProject(readFile(app.arguments().at(1)))};
        const Object component{workspaceOf(project)["graph"].toObject()};
        const Object branches{makeGraph(4, 8)};
        std::printf(
            "# kind,workload,mode,threads,cache,sample,first_observer_ms,first_callback_ms,dispatch_ms,total_ms,"
            "cache_hits,operations\n");
        for (bool reuse : {false, true})
        {
            measureExecution("four-branches-of-eight", branches, registry, calls, {}, "b3-n7", 1280, 32, reuse);
            measureExecution("four-branches-of-eight", branches, registry, calls, {ExecutionOptions::Parallel, 4},
                             "b3-n7", 1280, 32, reuse);
            measureExecution("embedded-scale-twice", component, registry, calls, {}, "tool", 42, 3, reuse);
        }
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
