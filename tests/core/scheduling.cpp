#include "support.h"
#include "../../src/flow/graphTypes.h"
#include <smartflow/graphData.h>
#include <smartflow/runner.h>
#include <smartflow/validation.h>
#include <QSemaphore>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <limits>
#include <mutex>
#include <thread>
#include <utility>
using namespace smartflow;
using namespace std::chrono;

static const ExecutionOptions parallel4{ExecutionOptions::Parallel, 4};
static const std::atomic_bool stop{false};
static const QList<Port> numberIn{{"x", "number"}};
static const QList<Port> numberOut{{"n", "number"}};
// Methods with this policy use the same device, so they never overlap.
static const Execution device{true, 1, {"device"}};

// Most steps here have one reentrant method, called free.
static Step freeStep(QString id, QList<Port> inputs, QList<Port> outputs, Operation run, Operation preview = {})
{
    return Step{id, id, inputs, outputs, {reentrantMethod("free", run, preview)}};
}

static Object node(QString id, QString stepType, Object params = {})
{
    return Object{{"id", id}, {"stepType", ref(stepType)}, {"algorithm", ref("free")}, {"params", params}};
}

static Object wire(QString from, QString to, QString output = "n", QString input = "x")
{
    return Object{{"from", endpoint(from, output)}, {"to", endpoint(to, input)}};
}

static Step flakyStep()
{
    return freeStep("flaky", {}, numberOut,
                    [](const Invocation& c) -> QJsonValue
                    {
                        if (c.params["fail"].toBool())
                            throw std::runtime_error("boom");
                        return c.params["value"].toInt(1);
                    });
}

// "flaky" returns its value or fails, and "next" adds one to its input.
static void addFlakyAndNext(Registry& registry)
{
    registry.add(flakyStep());
    registry.add(freeStep("next", numberIn, numberOut, [](const Invocation& c) { return c.inputs["x"].toInt() + 1; }));
}

// One node without wires. Each test registers its own "single" step.
static Object singleNodeGraph()
{
    return {{"schemaVersion", 2}, {"id", "alone"}, {"nodes", Array{node("one", "single")}}, {"edges", Array{}}};
}

static void overlapFollowsPolicyAndBudget()
{
    std::atomic_int active{0};
    std::atomic_int peak{0};
    std::atomic_int wanted{1};
    std::atomic_int threads{0};
    // A step that stays busy until the wanted number of steps overlap, or a short time has passed.
    auto busy{[&](const Invocation& c)
              {
                  int now{++active};
                  int seen{peak.load()};
                  while (now > seen && !peak.compare_exchange_weak(seen, now))
                  {
                  }
                  threads = c.threads;
                  steady_clock::time_point until{steady_clock::now() + milliseconds(wanted > 1 ? 3000 : 30)};
                  while (peak < wanted && steady_clock::now() < until)
                      std::this_thread::sleep_for(milliseconds(1));
                  if (wanted == 1)
                      std::this_thread::sleep_for(milliseconds(20));
                  --active;
                  return 1;
              }};
    Registry r;
    r.add({"work",
           "Work",
           {},
           numberOut,
           {{"guarded", "Guarded", {}, busy},
            {"free", "Free", {}, busy, {}, {true}},
            {"wide", "Wide", {}, busy, {}, {true, 3}},
            {"locked", "Locked", {}, busy, {}, {true, 1, {"device"}}},
            {"bound", "Bound", {}, busy, {}, {true, 1, {"device", "other"}}}}});
    auto independent{[](QStringList methods)
                     {
                         Array nodes;
                         int i{0};
                         for (auto id : {"a", "b", "c", "d"})
                             nodes.append(Object{{"id", id},
                                                 {"stepType", ref("work")},
                                                 {"algorithm", ref(methods[i++ % methods.size()])},
                                                 {"params", Object{}}});
                         return Object{{"schemaVersion", 2}, {"id", "wide"}, {"nodes", nodes}, {"edges", Array{}}};
                     }};
    auto peakOf{[&](QString methods, ExecutionOptions options, int expectOverlap)
                {
                    active = 0, peak = 0, wanted = expectOverlap;
                    Object run{execute(independent(methods.split(' ')), r, {}, stop, {}, nullptr, options)};
                    check(run["phase"] == "complete" && run["completed"] == 4 && run["total"] == 4);
                    return peak.load();
                }};
    check(peakOf("free", parallel4, 4) == 4 && threads == 1);                       // reentrant steps overlap
    check(peakOf("free", {ExecutionOptions::Parallel, 2}, 2) == 2);                 // within the budget
    check(peakOf("free", {ExecutionOptions::Sequential, 4}, 1) == 1);               // one at a time
    check(peakOf("guarded", parallel4, 1) == 1);                                    // the default policy
    check(peakOf("locked", parallel4, 1) == 1);                                     // a shared resource
    check(peakOf("wide", parallel4, 1) == 1 && threads == 3);                       // 3 + 3 exceeds 4
    check(peakOf("wide", {ExecutionOptions::Parallel, 2}, 1) == 1 && threads == 2); // bounded by the budget
    check(peakOf("wide", {ExecutionOptions::Parallel, 64}, 4) == 4 && threads == 3);
    check(peakOf("locked bound", parallel4, 1) == 1); // two methods, one resource
    check(peakOf("guarded free", parallel4, 3) == 3); // one guarded step beside both free ones
}

static void failureSkipsOnlyItsConsumers()
{
    // One failure skips its consumers; the other branch still finishes.
    Registry r;
    addFlakyAndNext(r);
    Object branches{{"schemaVersion", 2},
                    {"id", "branches"},
                    {"nodes", Array{node("c", "next"), node("b", "next"), node("a", "flaky", {{"fail", true}}),
                                    node("e", "next"), node("d", "flaky", {{"value", 5}})}},
                    {"edges", Array{wire("a", "b"), wire("b", "c"), wire("d", "e")}}};
    check(validate(branches, r).isEmpty());
    for (auto options : {ExecutionOptions{}, parallel4})
    {
        Object run{execute(branches, r, {}, stop, {}, nullptr, options)};
        check(run["phase"] == "failed" && run["completed"] == 2 && run["total"] == 5);
        check(status(run, "a")["status"] == "failed" && status(run, "a")["reason"] == "boom");
        for (auto id : {"b", "c"})
            check(status(run, id)["status"] == "skipped" && !status(run, id)["reason"].toString().isEmpty());
        check(run["outputs"] == Object{{"d", 5}, {"e", 6}} && status(run, "e")["status"] == "complete");
        check(run["diagnostics"].toArray().contains("a: boom"));
    }

    // Unknown exceptions are translated into a node failure too.
    r.add(freeStep("odd", {}, numberOut, [](const Invocation&) -> QJsonValue { throw 42; }));
    Object strange{branches};
    strange["nodes"] = Array{node("a", "odd"), node("b", "next"), node("d", "flaky", {{"value", 5}})};
    strange["edges"] = Array{wire("a", "b")};
    for (auto options : {ExecutionOptions{}, parallel4})
    {
        Object run{execute(strange, r, {}, stop, {}, nullptr, options)};
        check(run["phase"] == "failed" && !status(run, "a")["reason"].toString().isEmpty());
        check(status(run, "b")["status"] == "skipped" && run["outputs"] == Object{{"d", 5}});
    }
}

static void failedStepReleasesItsResource()
{
    // Anything an operation throws fails its own step only.
    Registry r;
    addFlakyAndNext(r);
    const auto useDevice = [](const Invocation& call)
    {
        if (call.params.value("fail").toBool())
            throw std::runtime_error("Device failed.");
        return 3;
    };
    r.add({"exclusive", "Exclusive", {}, numberOut, {{"free", "Free", {}, useDevice, {}, device}}});
    const Object recovery{{"schemaVersion", 2},
                          {"id", "release"},
                          {"nodes", Array{node("after", "next"), node("fail", "exclusive", {{"fail", true}}),
                                          node("other", "exclusive"), node("skipped", "next")}},
                          {"edges", Array{wire("fail", "skipped"), wire("other", "after")}}};
    const Object recovered{execute(recovery, r, {}, stop, {}, nullptr, parallel4)};
    check(status(recovered, "skipped")["status"] == "skipped" &&
          recovered["outputs"] == Object{{"other", 3}, {"after", 4}});
    check(status(recovered, "other")["startedMs"].toDouble() >= status(recovered, "fail")["finishedMs"].toDouble());
}

static void readyStepsRunInFileOrder()
{
    std::mutex mutex;
    QStringList order;
    Registry r;
    r.add(flakyStep());
    r.add(freeStep("next", numberIn, numberOut,
                   [&](const Invocation& c)
                   {
                       std::lock_guard<std::mutex> lock{mutex};
                       order << QString::number(c.inputs["x"].toInt());
                       return c.inputs["x"].toInt() + 1;
                   }));
    // Sequential runs take the first ready step in file order, as before.
    const Object chain{{"schemaVersion", 2},
                       {"id", "chain"},
                       {"nodes", Array{node("c", "next"), node("a", "flaky", {{"value", 10}}), node("b", "next"),
                                       node("e", "next"), node("d", "flaky", {{"value", 20}})}},
                       {"edges", Array{wire("a", "c"), wire("d", "b"), wire("b", "e")}}};
    Array sequence;
    const ExecutionPlan ordered{chain, r};
    const Object sequential{ordered.run({}, stop,
                                        [&](const Object& snap)
                                        {
                                            for (auto id : snap["nodes"].toObject().keys())
                                                if (status(snap, id)["status"] == "running" && !sequence.contains(id))
                                                    sequence.append(id);
                                        })};
    check(sequence == Array{"a", "c", "d", "b", "e"} && order == QStringList({"10", "20", "21"}));
    check(stableReport(sequential) == stableReport(execute(chain, r, {}, stop)));
    const Object parallel{ordered.run(
        {}, stop,
        [&](const Object& snapshot)
        {
            for (const QJsonValue connection : chain.value("edges").toArray())
            {
                const detail::GraphEdge edge{detail::GraphEdge::fromJson(connection.toObject())};
                if (status(snapshot, edge.to.node.value)["status"] != "waiting")
                    check(status(snapshot, edge.from.node.value)["status"] == "complete");
            }
        },
        nullptr, parallel4)};
    check(stableReport(parallel) == stableReport(sequential));
    check(stableReport(parallel) == stableReport(execute(chain, r, {}, stop, {}, nullptr, parallel4)));
}

static void outputsAreNamedByPort()
{
    Registry r;
    addFlakyAndNext(r);
    // Several outputs: each port is wired by name, and the whole return value is cached.
    int splits{0};
    const QList<Port> splitOut{{"low", "number"}, {"high", "number"}, {"name", "text"}};
    r.add(freeStep("split", numberIn, splitOut,
                   [&](const Invocation& c) -> QJsonValue
                   {
                       ++splits;
                       int x{c.inputs["x"].toInt()};
                       Object ports{{"low", x - 1}, {"high", x + 1}};
                       if (!c.params["partial"].toBool())
                           ports["name"] = "split";
                       return ports;
                   }));
    Object fan{{"schemaVersion", 2},
               {"id", "fan"},
               {"nodes", Array{node("in", "flaky", {{"value", 10}}), node("s", "split"), node("lo", "next"),
                               node("hi", "next")}},
               {"edges", Array{wire("in", "s"), wire("s", "lo", "low"), wire("s", "hi", "high")}}};
    check(validate(fan, r).isEmpty());
    check(!wireIssue(fan, r, endpoint("s", "name"), endpoint("lo", "x")).isEmpty()); // text into number
    check(!wireIssue(fan, r, endpoint("s", "n"), endpoint("lo", "x")).isEmpty());    // no such port
    Cache cache;
    for (auto options : {ExecutionOptions{}, parallel4})
    {
        Object run{execute(fan, r, {}, stop, {}, &cache, options)};
        check(run["phase"] == "complete" && splits == 1);
        check(run["values"].toObject()["s"] == Object{{"low", 9}, {"high", 11}, {"name", "split"}});
        check(run["outputs"].toObject()["s"] == 9); // the first declared port
        check(run["outputs"].toObject()["lo"] == 10 && run["outputs"].toObject()["hi"] == 12);
        check(run["values"].toObject()["hi"] == Object{{"n", 12}});
        check(status(run, "s")["status"] == (options.mode ? "reused" : "complete"));
    }
    Object partial{fan};
    partial["nodes"] = Array{node("in", "flaky", {{"value", 10}}), node("s", "split", {{"partial", true}}),
                             node("lo", "next"), node("hi", "next")};
    Object incomplete{execute(partial, r, {}, stop, {}, &cache)};
    check(incomplete["phase"] == "failed" && status(incomplete, "s")["reason"].toString().contains("name"));
    check(status(incomplete, "lo")["status"] == "skipped" && !incomplete["values"].toObject().contains("s"));
    check(execute(partial, r, {}, stop, {}, &cache)["phase"] == "failed" && splits == 3); // failures are not cached
}

static void singleOutputTakesTheWholeValue()
{
    Registry r;
    // One output takes the returned value as it is, and a step without outputs keeps its return value.
    const QList<Port> onlyOut{{"only", "number"}};
    r.add(freeStep("single", {}, onlyOut, [](const Invocation&) { return 7; }));
    r.add(freeStep("sink", numberIn, {}, [](const Invocation& c) { return c.inputs["x"]; }));
    Object ends{{"schemaVersion", 2},
                {"id", "ends"},
                {"nodes", Array{node("one", "single"), node("end", "sink")}},
                {"edges", Array{wire("one", "end", "only")}}};
    Object ended{execute(ends, r, {}, stop)};
    check(ended["phase"] == "complete" && ended["outputs"] == Object{{"one", 7}, {"end", 7}});
    check(ended["values"] == Object{{"one", Object{{"only", 7}}}, {"end", Object{}}});
    // A wider output declaration is computed again.
    Registry changed;
    changed.add(
        freeStep("single", {}, {{"only", "number"}, {"more", "number"}},
                 [](const Invocation& c) -> QJsonValue {
                     return c.params["raw"].toBool() ? QJsonValue(7) : QJsonValue(Object{{"only", 1}, {"more", 2}});
                 }));
    const Object alone{singleNodeGraph()};
    Cache shared;
    check(execute(alone, r, {}, stop, {}, &shared)["outputs"] == Object{{"one", 7}});
    Object again{execute(alone, changed, {}, stop, {}, &shared)};
    check(status(again, "one")["status"] == "complete" && again["values"].toObject()["one"].toObject()["more"] == 2);
    // Several outputs need an object keyed by port.
    Object raw{alone};
    raw["nodes"] = Array{node("one", "single", {{"raw", true}})};
    check(status(execute(raw, changed, {}, stop), "one")["reason"] == "Missing output only.");
}

static void invalidCachedNumbersAreComputedAgain()
{
    // A cached result with the right port but an invalid numeric value must also be computed again.
    Registry numeric;
    numeric.addOutputValidator("number@1", [](const QJsonValue&) { return QString{}; });
    numeric.add(freeStep("single", {}, {{"only", "number@1"}}, [](const Invocation&) { return 7; }));
    const Object alone{singleNodeGraph()};
    Cache numericCache;
    check(execute(alone, numeric, {}, stop, {}, &numericCache)["outputs"] == Object{{"one", 7}});
    for (const QJsonValue& invalid : {QJsonValue{"seven"}, QJsonValue{std::numeric_limits<double>::infinity()}})
    {
        check(numericCache.size() == 1);
        numericCache.begin().value() = invalid;
        const Object recomputed{execute(alone, numeric, {}, stop, {}, &numericCache)};
        check(status(recomputed, "one")["status"] == "complete" && recomputed["outputs"] == Object{{"one", 7}});
        const Object reused{execute(alone, numeric, {}, stop, {}, &numericCache)};
        check(status(reused, "one")["status"] == "reused" && reused["outputs"] == Object{{"one", 7}});
    }
}

static void validatorsCheckSettledPorts()
{
    // Registered types check settled ports only, including each cache hit. Unknown types stay opaque.
    Registry host;
    int validations{0};
    host.addOutputValidator("host.marker@1",
                            [&](const QJsonValue& value) -> QString
                            {
                                ++validations;
                                if (value == "throw")
                                    throw std::runtime_error("Invalid marker.");
                                if (value == "throw-unknown")
                                    throw 42;
                                return value == "ready" ? QString{} : QString{"Expected a ready marker."};
                            });
    const QList<Port> hostOut{{"only", "host.marker@1"}, {"opaque", "host.opaque@1"}};
    QString marker{"ready"};
    const Object preview{{"only", "working"}};
    const Object validPorts{{"only", "ready"}, {"opaque", Array{"a", 2}}};
    host.add(freeStep("single", {}, hostOut,
                      [&](const Invocation& c)
                      {
                          c.publish(preview);
                          return Object{{"only", marker}, {"opaque", validPorts.value("opaque")}};
                      }));
    const Object alone{singleNodeGraph()};
    Cache hostCache;
    bool sawHostPreview{false};
    const Object accepted{execute(
        alone, host, {}, stop,
        [&](const Object& snapshot)
        {
            if (status(snapshot, "one")["preview"] == preview)
            {
                check(validations == 0 && snapshot["values"].toObject().isEmpty());
                sawHostPreview = true;
            }
        },
        &hostCache, parallel4)};
    check(sawHostPreview && validations == 1 && accepted["values"].toObject()["one"] == validPorts);
    const Object reusedHost{execute(alone, host, {}, stop, {}, &hostCache)};
    check(status(reusedHost, "one")["status"] == "reused" && validations == 2 && hostCache.size() == 1);
    hostCache.begin().value() = Object{{"only", "working"}, {"opaque", QJsonValue::Null}};
    const Object repaired{execute(alone, host, {}, stop, {}, &hostCache)};
    check(status(repaired, "one")["status"] == "complete" && validations == 4 &&
          repaired["values"].toObject()["one"] == validPorts);

    for (const auto& [invalidMarker, reason] :
         {std::pair{"working", "Expected a ready marker."}, std::pair{"throw", "Invalid marker."},
          std::pair{"throw-unknown", "The output validator threw an exception."}})
    {
        marker = invalidMarker;
        // An invalid cached value is removed even when the fresh invocation also fails.
        Cache rejectedCache{hostCache};
        rejectedCache.begin().value() = Object{{"only", marker}, {"opaque", QJsonValue::Null}};
        const Object rejected{execute(alone, host, {}, stop, {}, &rejectedCache, parallel4)};
        check(status(rejected, "one")["status"] == "failed" && rejected["outputs"].toObject().isEmpty());
        check(rejected["diagnostics"].toArray().contains(QString("one: Output only: ") + reason));
        check(rejectedCache.isEmpty());
    }
}

static void progressOnlyMovesForward()
{
    // Progress moves forward only and ends at 1; a step waiting for a thread is ready.
    Registry r;
    r.add(freeStep("paced", {}, numberOut,
                   [&](const Invocation& c)
                   {
                       for (double f : {.2, .1, .6, 2.})
                           c.progress(f);
                       std::this_thread::sleep_for(milliseconds(30));
                       return 1;
                   }));
    Object two{{"schemaVersion", 2},
               {"id", "two"},
               {"nodes", Array{node("p", "paced"), node("q", "paced")}},
               {"edges", Array{}}};
    for (auto options : {ExecutionOptions{}, ExecutionOptions{ExecutionOptions::Parallel, 1}})
    {
        QList<double> fractions;
        bool queued{false};
        Object run{execute(
            two, r, {}, stop,
            [&](Object snap)
            {
                Object p{status(snap, "p")};
                if (p.contains("fraction"))
                    fractions << p["fraction"].toDouble();
                queued |= p["status"] == "running" && status(snap, "q")["status"] == "ready";
            },
            nullptr, options)};
        check(std::is_sorted(fractions.begin(), fractions.end()) && fractions.contains(1.) && !fractions.contains(.1) &&
              queued);
        if (!options.mode) // every sequential progress call is delivered as it happens
            check(fractions.contains(.2) && fractions.contains(.6));
        check(status(run, "p")["fraction"] == 1 && status(run, "q")["fraction"] == 1);
        check(status(run, "q")["startedMs"].toDouble() >= status(run, "p")["finishedMs"].toDouble());
    }
}

static void helperThreadsReportOnTheCaller()
{
    // Progress and values published from an operation's own thread are safe in both modes.
    Registry r;
    r.add(freeStep("remote", {}, numberOut,
                   [](const Invocation& c)
                   {
                       std::thread helper{[&]
                                          {
                                              c.publish(5);
                                              c.progress(.5);
                                          }};
                       helper.join();
                       return 6;
                   }));
    Object far{{"schemaVersion", 2}, {"id", "far"}, {"nodes", Array{node("p", "remote")}}, {"edges", Array{}}};
    for (auto options : {ExecutionOptions{}, parallel4})
    {
        bool half{false};
        bool previewed{false};
        std::thread::id calling{std::this_thread::get_id()};
        Object run{execute(
            far, r, {}, stop,
            [&](Object snap)
            {
                check(std::this_thread::get_id() == calling);
                half |= status(snap, "p")["fraction"] == .5;
                previewed |= status(snap, "p")["preview"] == 5;
            },
            nullptr, options)};
        check(half && previewed && run["outputs"] == Object{{"p", 6}});
    }
}

static void previewsFollowThePolicy()
{
    // Previews reach waiting steps in Parallel mode too, but never beside a step their policy excludes.
    std::atomic_int guardedActive{0};
    std::atomic_bool overlapped{false};
    std::atomic_bool viewed{false};
    Registry r;
    r.add(freeStep("emit", {}, numberOut,
                   [](const Invocation& c)
                   {
                       c.publish(2);
                       std::this_thread::sleep_for(milliseconds(c.params["ms"].toInt()));
                       return 3;
                   }));
    auto doubled{[&](const Invocation& c)
                 {
                     if (++guardedActive > 1)
                         overlapped = true;
                     std::this_thread::sleep_for(milliseconds(c.inputs.contains("x") ? 0 : 60));
                     --guardedActive;
                     return c.inputs["x"].toInt() * 2;
                 }};
    auto peek{[&](const Invocation& c)
              {
                  overlapped = overlapped || guardedActive > 0;
                  viewed = true;
                  return c.inputs["x"].toInt() * 2;
              }};
    r.add({"view",
           "View",
           {{"x", "number", true}},
           numberOut,
           {reentrantMethod("free", doubled, peek), plainMethod("guarded", doubled, peek)}});
    auto viewer{[&](QString id, QString method)
                {
                    Object n{node(id, "view")};
                    n["algorithm"] = ref(method);
                    return n;
                }};
    Object watched{{"schemaVersion", 2},
                   {"id", "watched"},
                   {"nodes", Array{node("e", "emit", {{"ms", 10}}), viewer("v", "free")}},
                   {"edges", Array{wire("e", "v")}}};
    bool sawPreview{false};
    Object shown{execute(
        watched, r, {}, stop, [&](Object snap) { sawPreview |= status(snap, "v")["preview"] == 4; }, nullptr,
        parallel4)};
    check(sawPreview && shown["outputs"].toObject()["v"] == 6 && !status(shown, "v").contains("preview"));
    // "lone" is a guarded step running for 60 ms; "v" is guarded too, so its preview has to wait.
    watched["nodes"] = Array{viewer("lone", "guarded"), node("e", "emit", {{"ms", 10}}), viewer("v", "guarded")};
    overlapped = false, viewed = false;
    shown = execute(watched, r, {}, stop, {}, nullptr, parallel4);
    check(shown["phase"] == "complete" && shown["outputs"].toObject()["v"] == 6 && !overlapped && !viewed);
}

static void failedPreviewsClearTheChain()
{
    // Both an explicit retraction and an exception clear the entire chain of derived previews.
    // The final operation reads only the settled port, even after a later valid preview.
    Registry r;
    r.add(freeStep("burst", {}, numberOut,
                   [](const Invocation& call)
                   {
                       for (int value : {1, 2, 3, 4, 5})
                           call.publish(value);
                       return 6;
                   }));
    r.add(freeStep(
        "relay", numberIn, {{"alias", "number"}, {"other", "number"}},
        [](const Invocation& call) {
            return Object{{"alias", call.inputs.value("x").toInt() * 10}, {"other", 0}};
        },
        [](const Invocation& call) -> QJsonValue
        {
            const int value{call.inputs.value("x").toInt()};
            if (value == 2)
                return QJsonValue::Undefined;
            if (value == 4)
                throw std::runtime_error("Preview unavailable");
            return Object{{"alias", value * 10}};
        }));
    Array received;
    r.add(freeStep(
        "tail", numberIn, numberOut, [](const Invocation& call) { return call.inputs.value("x"); },
        [&](const Invocation& call)
        {
            received.append(call.inputs.value("x"));
            return call.inputs.value("x");
        }));
    const Object series{{"schemaVersion", 2},
                        {"id", "series"},
                        {"nodes", Array{node("last", "tail"), node("middle", "relay"), node("first", "burst")}},
                        {"edges", Array{wire("middle", "last", "alias"), wire("first", "middle")}}};
    for (const ExecutionOptions options : {ExecutionOptions{}, parallel4})
    {
        received = {};
        Array retracted;
        const Object result{execute(
            series, r, {}, stop,
            [&](const Object& snapshot)
            {
                const QJsonValue published{status(snapshot, "first").value("preview")};
                if ((published == 2 || published == 4) && !status(snapshot, "middle").contains("preview") &&
                    !status(snapshot, "last").contains("preview"))
                    retracted.append(published);
            },
            nullptr, options)};
        if (options.mode == ExecutionOptions::Sequential)
            check(retracted == Array{2, 4});
        check(received == Array{10, 30, 50} && result["diagnostics"].toArray().isEmpty());
        check(result["phase"] == "complete" && result["outputs"].toObject()["last"] == 60 &&
              !status(result, "last").contains("preview"));
    }
}

static void busyResourceRetractsPreviews()
{
    // The device becomes busy after a valid derived preview. Retracting its input must not invoke
    // the protected callback or let the independent device update consume stale derived values.
    QSemaphore initial;
    QSemaphore locked;
    QSemaphore invalidated;
    QSemaphore posted;
    const auto waitFor = [](QSemaphore& signal)
    {
        if (!signal.tryAcquire(1, 5000))
            throw std::runtime_error("Preview synchronization timed out.");
    };
    Registry r;
    r.add(freeStep("signal", {}, numberOut,
                   [&](const Invocation& call)
                   {
                       if (call.params.value("gate").toBool())
                           waitFor(initial);
                       else
                       {
                           call.publish(1);
                           waitFor(locked);
                           call.publish(2);
                           waitFor(posted);
                       }
                       return 3;
                   }));
    const auto echo = [](const Invocation& call) { return call.inputs.value("x"); };
    r.add(freeStep("unstable", numberIn, numberOut, echo,
                   [&](const Invocation& call)
                   {
                       if (call.inputs.value("x") == 2)
                       {
                           invalidated.release();
                           throw std::runtime_error("Preview failed.");
                       }
                       return echo(call);
                   }));
    int protectedCalls{0};
    const auto hold = [&](const Invocation& call)
    {
        if (call.params.value("hold").toBool())
        {
            locked.release();
            waitFor(invalidated);
            call.publish(5);
            posted.release();
        }
        return echo(call);
    };
    const auto countProtected = [&](const Invocation& call)
    {
        ++protectedCalls;
        return echo(call);
    };
    r.add({"protected", "Protected", numberIn, numberOut, {{"free", "Free", {}, hold, countProtected, device}}});
    int tailCalls{0};
    r.add(freeStep("merge", {{"x", "number"}, {"y", "number", true}}, numberOut, echo,
                   [&](const Invocation& call)
                   {
                       ++tailCalls;
                       initial.release();
                       return echo(call);
                   }));
    const Object contention{
        {"schemaVersion", 2},
        {"id", "contention"},
        {"nodes", Array{node("a", "signal"), node("b", "unstable"), node("c", "protected"), node("d", "merge"),
                        node("gate", "signal", {{"gate", true}}), node("x", "protected", {{"hold", true}})}},
        {"edges", Array{wire("a", "b"), wire("b", "c"), wire("c", "d"), wire("gate", "x"), wire("x", "d", "n", "y")}}};
    bool cleared{false};
    const Object finalResult{execute(
        contention, r, {}, stop,
        [&](const Object& snapshot)
        {
            if (status(snapshot, "x")["preview"] == 5)
                cleared = !status(snapshot, "c").contains("preview") && !status(snapshot, "d").contains("preview");
        },
        nullptr, parallel4)};
    check(finalResult["phase"] == "complete" && finalResult["outputs"].toObject()["d"] == 3);
    check(cleared && protectedCalls == 1 && tailCalls == 1);
}

static void cancellationStopsTheRun()
{
    // Cancelling a parallel run lets running steps stop cooperatively and starts nothing else.
    std::atomic_int began{0};
    Registry r;
    addFlakyAndNext(r);
    r.add(freeStep("patient", {}, numberOut,
                   [&](const Invocation& c)
                   {
                       ++began;
                       while (!c.cancelled())
                           std::this_thread::sleep_for(milliseconds(1));
                       return 1;
                   }));
    Object held{
        {"schemaVersion", 2},
        {"id", "held"},
        {"nodes", Array{node("p", "patient"), node("q", "patient"), node("r", "patient"), node("after", "next")}},
        {"edges", Array{wire("p", "after")}}};
    std::atomic_bool halt{false};
    Object cancelled{execute(held, r, {}, halt,
                             [&](Object snap)
                             {
                                 if (status(snap, "p")["status"] == "running" &&
                                     status(snap, "q")["status"] == "running")
                                     halt = true;
                             },
                             nullptr, {ExecutionOptions::Parallel, 2})};
    check(cancelled["phase"] == "cancelled" && cancelled["outputs"].toObject().isEmpty());
    for (auto id : {"p", "q", "r", "after"})
        check(status(cancelled, id)["status"] == "cancelled");
    check(began == 2 && !status(cancelled, "r").contains("startedMs")); // "r" was ready and never started
}

static void observerAbortsWorkers()
{
    QSemaphore entered;
    std::atomic_int cancelled{0};
    std::atomic_int exited{0};
    int sequentialCalls{0};
    bool caughtInside{false};
    bool abandonedInside{false};
    const auto operation = [&](const Invocation& call)
    {
        if (call.context.contains("helper"))
        {
            ++sequentialCalls;
            if (call.context.value("helper").toBool())
            {
                std::thread helper{[&] { call.publish(5); }};
                helper.join();
            }
            else
            {
                try
                {
                    call.publish(5);
                }
                catch (...)
                {
                    caughtInside = true;
                }
                abandonedInside = call.cancelled();
                call.progress(.5);
            }
            return 7;
        }
        if (call.context.value("interrupt").toBool())
        {
            entered.release();
            const steady_clock::time_point deadline{steady_clock::now() + seconds(5)};
            while (!call.cancelled() && steady_clock::now() < deadline)
                std::this_thread::sleep_for(milliseconds(1));
            if (call.cancelled())
                ++cancelled;
            call.publish(-1);
            call.progress(.25);
            ++exited;
            throw std::runtime_error("Worker cleanup");
        }
        call.publish(5);
        return 7;
    };
    Registry registry;
    registry.add({"worker", "Worker", {}, {{"value", "number@1"}}, {reentrantMethod("parallel", operation)}});
    const Object first{
        {"id", "first"}, {"stepType", ref("worker")}, {"algorithm", ref("parallel")}, {"params", Object{}}};
    Object second{first};
    second["id"] = "second";
    const Object graph{{"schemaVersion", 2}, {"id", "shutdown"}, {"nodes", Array{first, second}}, {"edges", Array{}}};
    const ExecutionPlan plan{graph, registry};
    const ExecutionOptions options{ExecutionOptions::Parallel, 2};
    Cache cache;
    bool caught{false};
    try
    {
        plan.run(
            {{"interrupt", true}}, stop,
            [&](const Object& snapshot)
            {
                if (status(snapshot, "first")["status"] == "running" &&
                    status(snapshot, "second")["status"] == "running")
                {
                    check(entered.tryAcquire(2, 5000));
                    throw std::runtime_error("Observer aborted");
                }
            },
            &cache, options);
    }
    catch (const std::runtime_error& error)
    {
        caught = QString::fromUtf8(error.what()) == "Observer aborted";
    }
    check(caught && exited == 2 && cancelled == 2 && !stop && cache.isEmpty());

    // Inline delivery and draining a helper thread must propagate the original host exception.
    struct ObserverError
    {
    };

    for (bool helper : {false, true})
    {
        sequentialCalls = 0;
        bool rejected{false};
        bool observedAfterError{false};
        bool propagated{false};
        try
        {
            plan.run(
                {{"helper", helper}}, stop,
                [&](const Object& snapshot)
                {
                    if (rejected)
                        observedAfterError = true;
                    if (status(snapshot, "first")["preview"] == 5)
                    {
                        rejected = true;
                        throw ObserverError{};
                    }
                },
                &cache);
        }
        catch (const ObserverError&)
        {
            propagated = true;
        }
        check(propagated && rejected && !observedAfterError && sequentialCalls == 1 && cache.isEmpty());
        if (!helper)
            check(!caughtInside && abandonedInside);
    }

    // Neither the cancellation nor an event from the abandoned run can leak into the next one.
    bool stale{false};
    const Object fresh{plan.run(
        {}, stop,
        [&](const Object& snapshot)
        {
            for (const QString& id : snapshot.value("nodes").toObject().keys())
            {
                const Object step{status(snapshot, id)};
                stale |= step["preview"] == -1 || step["fraction"] == .25 || step["status"] == "failed";
            }
        },
        &cache, options)};
    check(!stale && fresh["phase"] == "complete" && fresh["diagnostics"].toArray().isEmpty() && cache.size() == 2);
    check(fresh["outputs"] == Object{{"first", 7}, {"second", 7}});
}

void schedulingTests()
{
    overlapFollowsPolicyAndBudget();
    failureSkipsOnlyItsConsumers();
    failedStepReleasesItsResource();
    readyStepsRunInFileOrder();
    outputsAreNamedByPort();
    singleOutputTakesTheWholeValue();
    invalidCachedNumbersAreComputedAgain();
    validatorsCheckSettledPorts();
    progressOnlyMovesForward();
    helperThreadsReportOnTheCaller();
    previewsFollowThePolicy();
    failedPreviewsClearTheChain();
    busyResourceRetractsPreviews();
    cancellationStopsTheRun();
    observerAbortsWorkers();
}
