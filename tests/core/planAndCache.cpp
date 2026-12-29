#include "support.h"
#include "../../src/flow/execution/resultCache.h"
#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <smartflow/runner.h>
#include <smartflow/validation.h>
#include <smartflow/workspaceData.h>
#include <QSemaphore>
#include <future>
#include <memory>
using namespace smartflow;

static void runReuseAndPreview()
{
    Registry r;
    int count{0};
    auto produce{[&](const Invocation& c)
                 {
                     ++count;
                     c.publish(2);
                     return 3;
                 }};
    r.add({"count", "Count", {}, {{"n", "number"}}, {plainMethod("add", produce)}});
    auto node{Object{{"id", "first"}, {"stepType", ref("count")}, {"algorithm", ref("add")}, {"params", Object{}}}};
    Object graph{{"schemaVersion", 2}, {"id", "test"}, {"nodes", Array{node}}, {"edges", Array{}}};
    check(validate(graph, r).isEmpty());
    Object w{workspaceFor(graph)};
    check(readWorkspace(w) == w);
    Cache cache;
    std::atomic_bool stop{false};
    int previews{0};
    Object run{execute(
        graph, r, {}, stop,
        [&](Object snap)
        {
            if (snap["nodes"].toObject()["first"].toObject().contains("preview"))
                ++previews;
        },
        &cache)};
    check(previews == 1 && run["outputs"].toObject()["first"] == 3);
    check(execute(graph, r, {}, stop, {}, &cache)["nodes"].toObject()["first"].toObject()["status"] == "reused" &&
          count == 1);
    // A provisional producer value can feed a lightweight preview; the batch operation gets the terminal
    // value.
    auto doubled{[](const Invocation& c) { return c.inputs.value("x").toInt() * 2; }};
    r.add({"sink", "Sink", {{"x", "number"}}, {{"out", "number"}}, {plainMethod("add", doubled, doubled)}});
    Object sink{node};
    sink["id"] = "second";
    sink["stepType"] = ref("sink");
    Object wired{graph};
    wired["nodes"] = Array{node, sink};
    wired["edges"] = Array{Object{{"from", endpoint("first", "n")}, {"to", endpoint("second", "x")}}};
    check(validate(wired, r).isEmpty());
    bool sawPreview{false};
    Object completed{execute(wired, r, {}, stop,
                             [&](Object snap) {
                                 sawPreview |=
                                     snap.value("nodes").toObject().value("second").toObject().value("preview") == 4;
                             })};
    check(sawPreview && completed.value("outputs").toObject().value("second") == 6);
    check(!wireIssue(wired, r, endpoint("second", "out"), endpoint("second", "x")).isEmpty());
    check(!wireIssue(wired, r, endpoint("first", "wrong"), endpoint("second", "x")).isEmpty());
    node["stepType"] = ref("missing");
    graph["nodes"] = Array{node};
    check(!validate(graph, r).isEmpty());
    check(execute(graph, r, {}, stop)["phase"] == "failed");
}

static void compilePlan()
{
    Registry registry;
    std::atomic_int calls{0};
    const auto invoke = [&](const Invocation& call)
    {
        ++calls;
        return call.params.value("number").toInt() + call.threads;
    };
    Method method{"native", "Native", {{"number", "Number", Number{7, 0}}}, invoke, invoke};
    method.execution.threadLimit = 3;
    registry.add({"configured", "Configured", {}, {{"value", "checked"}}, {method}});
    registry.addOutputValidator("checked",
                                [&](const QJsonValue&)
                                {
                                    ++calls;
                                    return QString{};
                                });
    const Object node{
        {"id", "first"}, {"stepType", ref("configured")}, {"algorithm", ref("native")}, {"params", Object{}}};
    Object graph{
        {"schemaVersion", 2}, {"id", "snapshot"}, {"nodes", Array{node}}, {"edges", Array{}}, {"future", "kept"}};
    const ExecutionPlan plan{graph, registry};
    check(plan.diagnostics().isEmpty() && !calls);
    const std::atomic_bool stop{false};
    const Object run{plan.run({}, stop, {}, nullptr, {ExecutionOptions::Parallel, 4})};
    check(run["graph"] == graph && run["outputs"] == Object{{"first", 10}} && calls == 2);

    calls = 0;
    auto reject = [&](const QStringList& issues)
    {
        const ExecutionPlan invalid{graph, registry};
        check(invalid.diagnostics() == issues && validate(graph, registry) == issues);
        Cache cache;
        const Object failed{invalid.run(
            {}, stop, [&](const Object&) { ++calls; }, &cache)};
        check(stableReport(failed) == stableReport(execute(graph, registry, {}, stop)));
        check(!calls && cache.isEmpty() && failed["phase"] == "failed" && failed["graph"] == graph);
        check(failed["diagnostics"] == Array::fromStringList(issues) && failed["completed"] == 0 &&
              failed["nodes"].toObject().isEmpty() && failed["scopes"].toObject().isEmpty());
    };
    Object other{node};
    other["id"] = "second";
    other["algorithm"] = ref("retired");
    graph["nodes"] = Array{node, other};
    reject({"second: missing method retired@1"});
    // An empty reference cannot be registered, so it cannot supply ports for a missing node.
    check(throws([&] { registry.add({{}, {}, {{"x", "checked"}}, {}, {plainMethod("native", invoke)}, 0}); }));
    graph["nodes"] = Array{node};
    graph["edges"] = Array{Object{{"from", endpoint("first", "value")}, {"to", endpoint("missing", "x")}}};
    reject({"first.value is incompatible with missing.x. Choose matching port types."});
    check(!wireIssue(graph, registry, endpoint("first", "value"), endpoint("missing", "x")).isEmpty());
}

static void planLifetime()
{
    const Object source{
        {"id", "source"}, {"stepType", ref("item")}, {"algorithm", ref("produce")}, {"params", Object{}}};
    Object sink{source};
    sink["id"] = "sink";
    const Object graph{{"schemaVersion", 2},
                       {"id", "retained"},
                       {"nodes", Array{sink, source}},
                       {"edges", Array{Object{{"from", endpoint("source", "out")}, {"to", endpoint("sink", "in")}}}}};

    std::weak_ptr<int> captured;
    int validations{0};
    const auto compile = [&]
    {
        Registry registry;
        auto factor{std::make_shared<int>(3)};
        captured = factor;
        const auto scale = [factor](const Invocation& call) { return call.inputs.value("in").toInt() * *factor; };
        const auto produce = [scale](const Invocation& call)
        {
            if (call.inputs.contains("in"))
                return scale(call);
            call.publish(2);
            return 7;
        };
        registry.add({"item",
                      "Item",
                      {{"in", "checked", true}},
                      {{"out", "checked"}},
                      {reentrantMethod("produce", produce, scale)}});
        registry.addOutputValidator("checked",
                                    [&validations](const QJsonValue&)
                                    {
                                        ++validations;
                                        return QString{};
                                    });
        Object original{graph};
        const ExecutionPlan plan{original, registry};
        original["nodes"] = Array{};
        registry.add({"other"});
        return ExecutionPlan{plan};
    };
    const std::atomic_bool stop{false};
    for (const ExecutionOptions::Mode mode : {ExecutionOptions::Sequential, ExecutionOptions::Parallel})
    {
        validations = 0;
        ExecutionPlan plan{compile()};
        check(!captured.expired() && !validations && plan.diagnostics().isEmpty());
        bool replaced{false};
        bool preview{false};
        const Object run{plan.run({}, stop,
                                  [&](const Object& snapshot)
                                  {
                                      // Replacing the host's last handle during observation cannot retire a running
                                      // plan.
                                      if (!replaced)
                                      {
                                          plan = ExecutionPlan{graph, Registry{}};
                                          replaced = true;
                                      }
                                      check(!captured.expired());
                                      preview |= status(snapshot, "sink")["preview"] == 6;
                                  },
                                  nullptr, {mode, 2})};
        check(replaced && !plan.diagnostics().isEmpty() && captured.expired() && validations == 2 && preview);
        check(run["graph"] == graph && run["phase"] == "complete" &&
              run["outputs"] == Object{{"source", 7}, {"sink", 21}});
    }
}

static void planCacheIdentity()
{
    const Object node{{"id", "source"}, {"stepType", ref("item")}, {"algorithm", ref("produce")}, {"params", Object{}}};
    const Object graph{{"schemaVersion", 2}, {"id", "cached"}, {"nodes", Array{node}}, {"edges", Array{}}};
    const std::atomic_bool stop{false};
    ExecutionPlanCache plans;
    Registry registry;
    const ExecutionPlan missing{plans.prepare(graph, registry)};
    check(!missing.diagnostics().isEmpty());
    // A copy for a worker shares the existing entry until that worker prepares different inputs.
    ExecutionPlanCache worker{plans};
    check(missing.diagnostics().isSharedWith(worker.prepare(graph, registry).diagnostics()));

    const auto registration = [](int number)
    {
        return Step{"item",
                    "Item",
                    {},
                    {{"value", "checked"}},
                    {plainMethod("produce", [number](const Invocation&) { return number; })}};
    };
    registry.add(registration(7));
    const Registry copy{registry};
    const ExecutionPlan seven{worker.prepare(graph, registry)};
    check(!missing.matches(graph, registry) && seven.matches(graph, copy));
    check(seven.run({}, stop)["outputs"] == Object{{"source", 7}});
    check(missing.diagnostics().isSharedWith(plans.prepare(graph, Registry{}).diagnostics()));
    plans = worker;

    Registry replacement;
    replacement.add(registration(9));
    check(!seven.matches(graph, replacement));
    check(plans.prepare(graph, replacement).run({}, stop)["outputs"] == Object{{"source", 9}});
    check(seven.run({}, stop)["outputs"] == Object{{"source", 7}});
    registry.addOutputValidator("checked", [](const QJsonValue&) { return QString{"rejected"}; });
    Registry accepted{copy};
    accepted.addOutputValidator("checked", [](const QJsonValue&) { return QString{}; });
    check(!seven.matches(graph, registry) && seven.matches(graph, copy));
    const ExecutionPlan rejected{plans.prepare(graph, registry)};
    check(!rejected.matches(graph, accepted) && rejected.run({}, stop)["phase"] == "failed");
    check(plans.prepare(graph, accepted).run({}, stop)["phase"] == "complete");

    Object changed{graph};
    changed["future"] = true;
    check(!seven.matches(changed, copy));
    check(plans.prepare(changed, accepted).run({}, stop)["graph"] == changed);
    check(!missing.diagnostics().isSharedWith(plans.prepare(graph, Registry{}).diagnostics()));
}

static void planRunIsolation()
{
    QSemaphore previewed;
    QSemaphore resume;
    std::atomic_bool cancelled{false};
    std::atomic_bool stopFirst{false};
    const std::atomic_bool stopSecond{false};
    std::atomic_int firstBudget{0};
    std::atomic_int secondBudget{0};
    const auto produce = [&](const Invocation& call)
    {
        const int value{call.context.value("value").toInt()};
        call.publish(-value);
        call.progress(value == 7 ? .25 : .75);
        if (value == 7)
        {
            firstBudget = call.threads;
            cancelled = resume.tryAcquire(1, 5000) && call.cancelled();
        }
        else
            secondBudget = call.threads;
        return value;
    };
    Method method{reentrantMethod("produce", produce)};
    method.execution.threadLimit = 3;
    Registry registry;
    registry.add({"item", "Item", {}, {{"value", "number@1"}}, {method}});
    const Object node{{"id", "source"}, {"stepType", ref("item")}, {"algorithm", ref("produce")}, {"params", Object{}}};
    const Object graph{{"schemaVersion", 2}, {"id", "overlap"}, {"nodes", Array{node}}, {"edges", Array{}}};
    ExecutionPlanCache plans;
    const ExecutionPlan plan{plans.prepare(graph, registry)};
    Cache firstCache;
    Cache secondCache;
    std::future<Object> pending{std::async(std::launch::async,
                                           [&]
                                           {
                                               return plan.run({{"value", 7}}, stopFirst,
                                                               [&](const Object& snapshot)
                                                               {
                                                                   const Object step{status(snapshot, "source")};
                                                                   if (step["preview"] == -7 && step["fraction"] == .25)
                                                                       previewed.release();
                                                               },
                                                               &firstCache, {ExecutionOptions::Parallel, 2});
                                           })};
    const bool overlapped{previewed.tryAcquire(1, 5000)};
    bool secondPreview{false};
    const Object completed{plan.run({{"value", 9}}, stopSecond,
                                    [&](const Object& snapshot)
                                    {
                                        const Object step{status(snapshot, "source")};
                                        secondPreview |= step["preview"] == -9 && step["fraction"] == .75;
                                    },
                                    &secondCache, {ExecutionOptions::Parallel, 4})};
    stopFirst = true;
    resume.release();
    const Object stopped{pending.get()};
    check(overlapped && cancelled && secondPreview && firstBudget == 2 && secondBudget == 3);
    check(stopped["phase"] == "cancelled" && stopped["outputs"].toObject().isEmpty() && firstCache.isEmpty());
    check(status(stopped, "source")["fraction"] == .25 && !status(stopped, "source").contains("preview") &&
          status(completed, "source")["fraction"] == 1 && !status(completed, "source").contains("preview"));
    check(stopped["id"] != completed["id"] && completed["phase"] == "complete" &&
          completed["outputs"] == Object{{"source", 9}} && secondCache.size() == 1);
    const ExecutionPlan reused{plans.prepare(graph, registry)};
    check(status(reused.run({{"value", 9}}, stopSecond, {}, &secondCache), "source")["status"] == "reused");
    const Object changed{reused.run({{"value", 11}}, stopSecond, {}, &secondCache)};
    check(secondBudget == 1 && changed["outputs"] == Object{{"source", 11}} && secondCache.size() == 2);
}

static void runContextSnapshot()
{
    const auto revision = [](const Invocation& call) { return call.context.value("revision"); };
    Registry registry;
    const auto produce = [revision](const Invocation& call)
    {
        call.publish(10);
        return revision(call);
    };
    const auto preview = [revision](const Invocation& call)
    { return call.inputs.value("input").toInt() + revision(call).toInt(); };
    registry.add({"source", "Source", {}, {{"value", "number@1"}}, {reentrantMethod("read", produce)}});
    registry.add({"sink",
                  "Sink",
                  {{"input", "number@1"}},
                  {{"value", "number@1"}},
                  {reentrantMethod("read", revision, preview)}});
    const Object source{
        {"id", "source"}, {"stepType", ref("source")}, {"algorithm", ref("read")}, {"params", Object{}}};
    const Object sink{{"id", "sink"}, {"stepType", ref("sink")}, {"algorithm", ref("read")}, {"params", Object{}}};
    const Object graph{
        {"schemaVersion", 2},
        {"id", "context-snapshot"},
        {"nodes", Array{source, sink}},
        {"edges", Array{Object{{"from", endpoint("source", "value")}, {"to", endpoint("sink", "input")}}}}};
    const ExecutionPlan plan{graph, registry};
    check(plan.diagnostics().isEmpty());
    const std::atomic_bool stop{false};
    const Object original{{"revision", 1}};
    const Object originalOutputs{{"source", 1}, {"sink", 1}};
    for (const ExecutionOptions::Mode mode : {ExecutionOptions::Sequential, ExecutionOptions::Parallel})
    {
        const ExecutionOptions options{mode, 2};
        for (const bool mutateAtStart : {true, false})
        {
            Object supplied{original};
            Cache cache;
            bool sawPreview{false};
            const auto update = [&](const Object& snapshot)
            {
                if (mutateAtStart || snapshot.value("outputs").toObject().contains("source"))
                    supplied["revision"] = 2;
                const QJsonValue preview{status(snapshot, "sink").value("preview")};
                if (!preview.isUndefined())
                {
                    check(preview == 11);
                    sawPreview = true;
                }
            };
            const Object first{mutateAtStart ? execute(graph, registry, supplied, stop, update, &cache, options)
                                             : plan.run(supplied, stop, update, &cache, options)};
            check(supplied.value("revision") == 2 && sawPreview && first.value("outputs") == originalOutputs);
            const Object reused{plan.run(original, stop, {}, &cache, options)};
            check(reused.value("outputs") == originalOutputs && status(reused, "source").value("status") == "reused" &&
                  status(reused, "sink").value("status") == "reused");
            const Object next{plan.run(supplied, stop, {}, &cache, options)};
            check(next.value("outputs") == Object{{"source", 2}, {"sink", 2}} &&
                  status(next, "source").value("status") == "complete" &&
                  status(next, "sink").value("status") == "complete");
        }
    }
}

static void cachedDefaults()
{
    auto registryWithDefault{[](double value)
                             {
                                 const Method method{"configured",
                                                     "Configured",
                                                     {{"value", "Value", Number{value}}},
                                                     [](const Invocation& call) { return call.params.value("value"); }};
                                 Registry registry;
                                 registry.add({"default-source", "Source", {}, {{"value", "number@1"}}, {method}});
                                 return registry;
                             }};
    const Registry seven{registryWithDefault(7)};
    const Registry nine{registryWithDefault(9)};
    Object node{
        {"id", "source"}, {"stepType", ref("default-source")}, {"algorithm", ref("configured")}, {"params", Object{}}};
    Object graph{{"schemaVersion", 2}, {"id", "defaults"}, {"nodes", Array{node}}, {"edges", Array{}}};
    const std::atomic_bool stop{false};
    Cache cache;

    const Object first{execute(graph, seven, {}, stop, {}, &cache)};
    check(first["outputs"] == Object{{"source", 7}} && status(first, "source")["status"] == "complete");
    const Object changed{execute(graph, nine, {}, stop, {}, &cache)};
    check(changed["outputs"] == Object{{"source", 9}} && status(changed, "source")["status"] == "complete");
    const Object repeated{execute(graph, nine, {}, stop, {}, &cache)};
    check(repeated["outputs"] == changed["outputs"] && status(repeated, "source")["status"] == "reused");

    node["params"] = Object{{"value", 9}};
    graph["nodes"] = Array{node};
    const Object explicitDefault{execute(graph, nine, {}, stop, {}, &cache)};
    check(explicitDefault["outputs"] == changed["outputs"] && status(explicitDefault, "source")["status"] == "reused");
    const Object overrideDefault{execute(graph, seven, {}, stop, {}, &cache)};
    check(overrideDefault["outputs"] == changed["outputs"] && status(overrideDefault, "source")["status"] == "reused");
}

static void cachedIdentity()
{
    const auto returned = [](int value) { return Object{{"value", value}, {"extra", 0}}; };
    auto registryFor{[returned](const QList<Port>& outputs, qint64 stepVersion, qint64 methodVersion, int baseValue)
                     {
                         Method method{plainMethod("produce", [returned, baseValue](const Invocation& call)
                                                   { return returned(baseValue + call.context["offset"].toInt()); })};
                         method.version = methodVersion;
                         Registry registry;
                         registry.add({"identity-source", "Source", {}, outputs, {method}, stepVersion});
                         return registry;
                     }};
    // One output takes the whole returned object. Several take one member each.
    const QList<Port> single{{"value", "opaque@1"}};
    const QList<Port> retyped{{"value", "opaque@2"}};
    const QList<Port> keyed{{"value", "opaque@2"}, {"extra", "opaque@2"}};
    Object node{
        {"id", "source"}, {"stepType", ref("identity-source")}, {"algorithm", ref("produce")}, {"params", Object{}}};
    Object graph{{"schemaVersion", 2}, {"id", "identity"}, {"nodes", Array{node}}, {"edges", Array{}}};
    const std::atomic_bool stop{false};
    Cache cache;
    auto checkResult{
        [&](const Registry& registry, int offset, const QJsonValue& expected, const QString& expectedStatus)
        {
            graph["nodes"] = Array{node};
            const QString id{node["id"].toString()};
            const Object run{execute(graph, registry, {{"offset", offset}}, stop, {}, &cache)};
            check(run["outputs"].toObject()[id] == expected && status(run, id)["status"] == expectedStatus);
        }};
    const Registry original{registryFor(single, 1, 1, 7)};
    checkResult(original, 0, returned(7), "complete");
    checkResult(original, 2, returned(9), "complete");
    checkResult(original, 0, returned(7), "reused");

    node["algorithm"] = ref("produce", 2);
    checkResult(registryFor(single, 1, 2, 8), 0, returned(8), "complete");
    node["stepType"] = ref("identity-source", 2);
    checkResult(registryFor(single, 2, 2, 9), 0, returned(9), "complete");

    // Both prior values still pass the new declarations, but the operation needs to run again.
    checkResult(registryFor(retyped, 2, 2, 10), 0, returned(10), "complete");
    const Registry keyedOutput{registryFor(keyed, 2, 2, 11)};
    checkResult(keyedOutput, 0, 11, "complete");
    checkResult(keyedOutput, 0, 11, "reused");
    node["id"] = "other";
    checkResult(keyedOutput, 0, 11, "complete");

    // Both lookup and reuse distinguish versions beyond the range of int.
    constexpr qint64 firstWideVersion{2147483648};
    constexpr qint64 secondWideVersion{2147483649};
    node["algorithm"] = Object{{"id", "produce"}, {"version", firstWideVersion}};
    checkResult(registryFor(keyed, 2, firstWideVersion, 12), 0, 12, "complete");
    node["algorithm"] = Object{{"id", "produce"}, {"version", secondWideVersion}};
    checkResult(registryFor(keyed, 2, secondWideVersion, 13), 0, 13, "complete");
    node["stepType"] = Object{{"id", "identity-source"}, {"version", firstWideVersion}};
    checkResult(registryFor(keyed, firstWideVersion, secondWideVersion, 14), 0, 14, "complete");
    node["stepType"] = Object{{"id", "identity-source"}, {"version", secondWideVersion}};
    checkResult(registryFor(keyed, secondWideVersion, secondWideVersion, 15), 0, 15, "complete");

    const Registry wrongStepType{registryFor(keyed, firstWideVersion, secondWideVersion, 16)};
    const Object missingStepType{execute(graph, wrongStepType, {{"offset", 0}}, stop, {}, &cache)};
    check(missingStepType["phase"] == "failed" && missingStepType["outputs"].toObject().isEmpty() &&
          missingStepType["diagnostics"].toArray().contains("other: missing step type identity-source@2147483649"));
    const Registry wrongMethod{registryFor(keyed, secondWideVersion, firstWideVersion, 17)};
    const Object missingMethod{execute(graph, wrongMethod, {{"offset", 0}}, stop, {}, &cache)};
    check(missingMethod["phase"] == "failed" && missingMethod["outputs"].toObject().isEmpty() &&
          missingMethod["diagnostics"].toArray().contains("other: missing method produce@2147483649"));
}

static void cachedResultsStayBounded()
{
    Registry registry;
    registry.add({"cached-source",
                  "Source",
                  {},
                  {{"value", "number@1"}},
                  {plainMethod("produce", [](const Invocation& call) { return call.context.value("value"); })}});
    const Object node{
        {"id", "source"}, {"stepType", ref("cached-source")}, {"algorithm", ref("produce")}, {"params", Object{}}};
    const Object graph{{"schemaVersion", 2}, {"id", "bounded-cache"}, {"nodes", Array{node}}, {"edges", Array{}}};
    const std::atomic_bool stop{false};
    Cache cache;
    check(execute(graph, registry, {{"value", 7}}, stop, {}, &cache)["outputs"] == Object{{"source", 7}});
    check(cache.size() == 1);
    const QByteArray originalKey{cache.firstKey()};

    // Prefixes sort before the real key. Longer keys with that prefix sort after it.
    for (int index{1}; index < 256; ++index)
        cache.insert(originalKey + QByteArray::number(index), index);
    for (int prefixLength{0}; prefixLength < 3; ++prefixLength)
        cache.insert(originalKey.left(prefixLength), prefixLength);
    check(cache.size() == 259);
    check(execute(graph, Registry{}, {}, stop, {}, &cache)["phase"] == "failed" && cache.size() == 259);
    const Object retained{execute(graph, registry, {{"value", 7}}, stop, {}, &cache)};
    check(status(retained, "source")["status"] == "reused" && cache.size() == 256 && cache.firstKey() == originalKey);

    // Replacing a different key in a full cache preserves the smallest existing key too.
    const QByteArray replacementKey{cache.lastKey()};
    const Object context{};
    detail::ResultCache results{&cache, registry, context};
    results.store(replacementKey, 700);
    check(cache.size() == 256 && cache.firstKey() == originalKey && cache.value(replacementKey) == 700);

    const Object added{execute(graph, registry, {{"value", 9}}, stop, {}, &cache)};
    check(status(added, "source")["status"] == "complete" && added["outputs"] == Object{{"source", 9}});
    check(cache.size() == 256 && !cache.contains(originalKey) && cache.value(replacementKey) == 700);
    const Object reused{execute(graph, registry, {{"value", 9}}, stop, {}, &cache)};
    check(status(reused, "source")["status"] == "reused" && reused["outputs"] == added["outputs"]);

    // Even an incoming key that sorts first gets the slot vacated by an existing key.
    const QByteArray evicted{cache.firstKey()};
    results.store(QByteArray{}, 800);
    check(cache.size() == 256 && cache.firstKey().isEmpty() && !cache.contains(evicted));
}

static void fullCacheKeepsResultsOfTheRun()
{
    Registry registry;
    registry.add({"next",
                  "Next",
                  {{"x", "number@1", true}},
                  {{"n", "number@1"}},
                  {reentrantMethod("add", [](const Invocation& call) { return call.inputs["x"].toInt() + 1; })}});
    const auto node = [](const QString& id) {
        return Object{{"id", id}, {"stepType", ref("next")}, {"algorithm", ref("add")}, {"params", Object{}}};
    };
    const auto graphOf = [](const Array& nodes, const Array& edges = {}) {
        return Object{{"schemaVersion", 2}, {"id", "full-cache"}, {"nodes", nodes}, {"edges", edges}};
    };
    const auto statuses = [](const Object& run, const QString& wanted)
    {
        int count{0};
        const auto nodes{run["nodes"].toObject()};
        for (const QString& id : nodes.keys())
            count += nodes[id].toObject()["status"] == wanted;
        return count;
    };
    // These keys sort after every key of a step, which is a hash.
    const auto fill = [](Cache& cache)
    {
        for (int index{0}; cache.size() < 256; ++index)
            cache.insert(QByteArray(40, '\xff') + QByteArray::number(index), index);
    };
    const Object single{graphOf({node("first")})};
    const Object pair{graphOf({node("first"), node("second")},
                              {Object{{"from", endpoint("first", "n")}, {"to", endpoint("second", "x")}}})};
    const std::atomic_bool stop{false};
    for (const ExecutionOptions::Mode mode : {ExecutionOptions::Sequential, ExecutionOptions::Parallel})
    {
        const ExecutionOptions options{mode, 4};
        // A result stored earlier in the run stays when a later step needs room.
        Cache cache;
        fill(cache);
        check(statuses(execute(pair, registry, {}, stop, {}, &cache, options), "complete") == 2 && cache.size() == 256);
        check(statuses(execute(pair, registry, {}, stop, {}, &cache, options), "reused") == 2);

        // So does a result the run took from the cache.
        cache.clear();
        execute(single, registry, {}, stop, {}, &cache, options);
        fill(cache);
        const Object extended{execute(pair, registry, {}, stop, {}, &cache, options)};
        check(status(extended, "first")["status"] == "reused" && status(extended, "second")["status"] == "complete");
        check(statuses(execute(pair, registry, {}, stop, {}, &cache, options), "reused") == 2 && cache.size() == 256);
    }

    // A run with more steps than the cache holds fills it once. The next run reuses all of these results.
    Array steps;
    for (int index{0}; index < 60; ++index)
        steps.append(node("s" + QString::number(index)));
    const Object component{
        {"componentVersion", 1}, {"id", "many"}, {"version", 1}, {"title", "Many"}, {"graph", graphOf(steps)}};
    Array instances;
    for (int index{0}; index < 5; ++index)
        instances.append(instanceNode(component, "tool" + QString::number(index)));
    const Object large{graphOf(instances)};
    Cache cache;
    fill(cache);
    const Object uncached{execute(large, registry, {}, stop)};
    const Object first{execute(large, registry, {}, stop, {}, &cache)};
    check(first["completed"] == 300 && first["outputs"] == uncached["outputs"] && cache.size() == 256);
    check(cache.lastKey().size() < 40); // nothing older is left
    const Cache kept{cache};
    for (const ExecutionOptions::Mode mode : {ExecutionOptions::Sequential, ExecutionOptions::Parallel})
    {
        int reused{0};
        const Object again{execute(large, registry, {}, stop, {}, &cache, {mode, 4})};
        for (const QString& id : again["scopes"].toObject().keys())
            reused += status(again, id)["status"] == "reused";
        check(again["completed"] == 300 && again["outputs"] == uncached["outputs"]);
        check(reused == 256 && cache == kept);
    }
}

void planAndCacheTests()
{
    runReuseAndPreview();
    compilePlan();
    planLifetime();
    planCacheIdentity();
    planRunIsolation();
    runContextSnapshot();
    cachedDefaults();
    cachedIdentity();
    cachedResultsStayBounded();
    fullCacheKeepsResultsOfTheRun();
}
