#include "support.h"
#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <smartflow/runner.h>
#include <smartflow/validation.h>
using namespace smartflow;

// Registry::add refuses these references. Nothing could run them before either.
static void incompleteReferences()
{
    Registry registry;
    registry.add({"declared", {}, {}, {{"n", "number"}}, {plainMethod("run", [](const Invocation&) { return 1; })}});
    const Object complete{
        {"id", "one"}, {"stepType", ref("declared")}, {"algorithm", ref("run")}, {"params", Object{}}};
    const auto graphOf = [](const Object& node) {
        return Object{{"schemaVersion", 2}, {"id", "g"}, {"nodes", Array{node}}, {"edges", Array{}}};
    };
    const auto componentWith = [&](const Object& node)
    {
        return Object{
            {"componentVersion", 1}, {"id", "tool"}, {"version", 1}, {"title", "Tool"}, {"graph", graphOf(node)}};
    };
    const auto instanceIssues = [&](const Object& node)
    { return validate(graphOf(instanceNode(componentWith(node), "tool")), registry); };
    check(structureIssue(graphOf(complete)).isEmpty() && componentIssue(componentWith(complete)).isEmpty());
    check(instanceIssues(complete).isEmpty());
    for (const char* reference : {"stepType", "algorithm"})
        for (const Object& incomplete : {ref(""), ref("declared", 0), ref("run", -1), Object{{"id", "run"}}, Object{}})
        {
            Object node{complete};
            node[reference] = incomplete;
            check(!structureIssue(graphOf(node)).isEmpty() && !componentIssue(componentWith(node)).isEmpty());
            check(!instanceIssues(node).isEmpty());
        }
}

static void stepDeclarations()
{
    const Method method{"run",
                        "Run",
                        {{"count", "Count", Number{2, 0, 5}},
                         {"on", "On", Toggle{true}},
                         {"name", "Name", Text{"a"}},
                         {"list", "List", Json{Array{1, 2}}}},
                        [](const Invocation& call) { return call.params; }};
    const Step step{"declared", "Declared", {{"z", "number"}, {"a", "number", true}}, {{"n", "number"}}, {method}};
    Registry registry;
    registry.add(step);
    const Step* found{registry.step(ref("declared"))};
    check(found && !registry.step(ref("declared", 2)) && !registry.step(ref("other")));
    check(registry.method(found, ref("run")) && !registry.method(found, ref("run", 2)) &&
          !registry.method(nullptr, ref("run")));
    // Ports keep their declared order.
    check(portNames(found->inputs) == QStringList({"z", "a"}) && findPort(found->inputs, "a")->optional &&
          !findPort(found->inputs, "z")->optional && !findPort(found->inputs, "n"));
    check(defaults(method) == Object{{"count", 2}, {"on", true}, {"name", "a"}, {"list", Array{1, 2}}});

    const auto refused = [](Step changed)
    {
        return throws(
            [&]
            {
                Registry target;
                target.add(changed);
            });
    };
    check(!refused(step) && throws([&] { registry.add(step); }));
    Step changed{step};
    changed.inputs.append(Port{"z", "text"});
    check(refused(changed));
    changed = step;
    changed.outputs.append(Port{"", "text"});
    check(refused(changed));
    changed = step;
    changed.methods.first().parameters.append({"on", "Again", Text{}});
    check(refused(changed));

    changed = step;
    changed.methods.append(method);
    check(refused(changed));
    changed.methods.last().version = 2;
    check(!refused(changed));

    // A graph cannot name a step type or method without an ID or with a version below 1, so neither can be registered.
    const auto refusal = [&step](const auto& change)
    {
        Step invalid{step};
        change(invalid);
        Registry target;
        try
        {
            target.add(invalid);
        }
        catch (const std::exception& error)
        {
            return QString::fromUtf8(error.what());
        }
        return QString{};
    };
    check(refusal([](Step& invalid) { invalid.id.clear(); }) == "Step type @1 needs an ID.");
    check(refusal([](Step& invalid) { invalid.version = 0; }) ==
          "Step type declared@0 needs a version of 1 or higher.");
    check(refusal([](Step& invalid) { invalid.methods.last().id.clear(); }) == "declared@1 method @1 needs an ID.");
    check(refusal([](Step& invalid) { invalid.methods.last().version = -1; }) ==
          "declared@1 method run@-1 needs a version of 1 or higher.");

    // Each parameter accepts the JSON type of its default, and a number stays in its range.
    Object node{{"id", "one"}, {"stepType", ref("source")}, {"algorithm", ref("run")}, {"params", Object{}}};
    registry.add({"source", "Source", {}, {{"n", "number"}}, {method}});
    const auto issues = [&](const Object& params)
    {
        node["params"] = params;
        return validate({{"schemaVersion", 2}, {"id", "p"}, {"nodes", Array{node}}, {"edges", Array{}}}, registry);
    };
    check(issues({{"count", 5}, {"on", false}, {"name", "b"}, {"list", Array{}}}).isEmpty());
    check(issues({{"count", 6}}) == QStringList{"one: invalid count."});
    check(issues({{"on", 1}, {"name", true}, {"list", 1}}) ==
          QStringList({"one: invalid on.", "one: invalid name.", "one: invalid list."}));
}

static void integerSettings()
{
    Registry registry;
    int calls{0};
    Method sample{plainMethod("sample",
                              [&](const Invocation& call)
                              {
                                  ++calls;
                                  return call.params["count"];
                              })};
    sample.parameters = {{"count", "Count", Number{2, 0, 5, true}}, {"weight", "Weight", Number{0.25, 0, 1}}};
    registry.add({"source", "Source", {}, {{"n", "number"}}, {sample}});
    const auto graph = [](const Object& params)
    {
        const Object node{{"id", "one"}, {"stepType", ref("source")}, {"algorithm", ref("sample")}, {"params", params}};
        return Object{{"schemaVersion", 2}, {"id", "p"}, {"nodes", Array{node}}, {"edges", Array{}}};
    };
    check(validate(graph({}), registry).isEmpty());
    check(validate(graph({{"count", 0}, {"weight", .75}}), registry).isEmpty());
    check(sample.parameters.first().typeIssue(6).isEmpty());
    check(!sample.parameters.first().typeIssue(3.5).isEmpty());
    check(validate(graph({{"count", 6}}), registry) == QStringList{"one: invalid count."});
    const Object fractional{graph({{"count", 3.5}})};
    check(validate(fractional, registry) == QStringList{"one: count must be an integer."});
    check(validate(graph({{"count", "3"}}), registry) == QStringList{"one: count must be an integer."});
    const std::atomic_bool stop{false};
    execute(fractional, registry, {}, stop);
    check(calls == 0);
    check(execute(graph({{"count", 5}}), registry, {}, stop)["outputs"].toObject()["one"] == 5 && calls == 1);
}

static void draftSettings()
{
    Registry registry;
    Method sample{plainMethod("sample", [](const Invocation&) { return 1; })};
    sample.parameters = {{"count", "Count", Number{2, 0, 5, true}}, {"weight", "Weight", Number{0.25, 0, 1}}};
    registry.add({"source", "Source", {{"input", "number"}}, {{"n", "number"}}, {sample}});
    const auto graph = [](const Object& params)
    {
        const Object unknown{
            {"id", "future"}, {"stepType", ref("unknown")}, {"algorithm", ref("read")}, {"params", params}};
        const Object missing{
            {"id", "unavailable"}, {"stepType", ref("source")}, {"algorithm", ref("sample", 2)}, {"params", params}};
        const Object known{
            {"id", "one"}, {"stepType", ref("source")}, {"algorithm", ref("sample")}, {"params", params}};
        return Object{{"schemaVersion", 2}, {"id", "p"}, {"nodes", Array{unknown, missing, known}}, {"edges", Array{}}};
    };
    const Object draft{graph({{"count", 6}, {"extension", "new"}})};
    check(!validate(draft, registry).isEmpty());
    check(registry.draftParameterIssue(draft).isEmpty());
    check(registry.draftParameterIssue(graph({})).isEmpty());
    check(registry.draftParameterIssue(graph({{"count", 3.5}}), DraftFields::Integers) ==
          "one count must be an integer.");
    check(registry.draftParameterIssue(graph({{"weight", "string"}}), DraftFields::Integers).isEmpty());
    check(registry.draftParameterIssue(graph({{"weight", "string"}})) == "one invalid weight.");
    check(draftParameterIssue(sample.parameters, {{"count", "3"}}, DraftFields::Integers) ==
          "count must be an integer.");
    Object legacy{draft};
    legacy["schemaVersion"] = 1;
    check(!registry.draftParameterIssue(legacy).isEmpty());
}

void registryTests()
{
    incompleteReferences();
    stepDeclarations();
    integerSettings();
    draftSettings();
}
