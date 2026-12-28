#include "support.h"
#include "../../src/flow/execution/runStatus.h"
#include "../../src/flow/execution/runnerReport.h"
#include <smartflow/component.h>
#include <smartflow/componentStorage.h>
#include <smartflow/graphData.h>
#include <smartflow/project.h>
#include <smartflow/runner.h>
#include <smartflow/validation.h>
#include <smartflow/workspaceData.h>
#include <algorithm>
#include <atomic>
using namespace smartflow;

static void instanceSummary()
{
    using detail::InstanceSummary;
    using detail::StepStatus;
    const QStringList names{"waiting", "ready", "running", "reused", "complete", "failed", "skipped", "cancelled"};
    for (const QString& name : names)
    {
        const std::optional<StepStatus> status{detail::statusFromText(name)};
        check(status && detail::statusText(*status) == name);
    }
    check(!detail::statusFromText("") && !detail::statusFromText("Ready"));
    for (const QString& name : {"running", "complete", "failed", "cancelled"})
    {
        const std::optional<detail::RunPhase> phase{detail::phaseFromText(name)};
        check(phase && detail::phaseText(*phase) == name);
    }
    check(!detail::phaseFromText("") && !detail::phaseFromText("ready") && !detail::phaseFromText("Complete"));

    struct Rule
    {
        QStringList steps;
        QString instance;
    };

    const QList<Rule> rules{
        {{"waiting", "ready", "complete", "reused", "skipped", "cancelled", "running", "failed"}, "failed"},
        {{"waiting", "ready", "complete", "reused", "skipped", "cancelled", "running"}, "running"},
        {{"waiting", "ready", "complete", "reused", "skipped", "cancelled"}, "cancelled"},
        {{"waiting", "ready", "complete", "reused", "skipped"}, "skipped"},
        {{"reused", "reused"}, "reused"},
        {{"reused", "complete"}, "complete"},
        {{"complete", "complete"}, "complete"},
        {{"waiting", "ready", "complete"}, "running"},
        {{"waiting", "reused"}, "running"},
        {{"waiting", "ready"}, "ready"},
        {{"waiting", "waiting"}, "waiting"},
    };
    for (const Rule& rule : rules)
    {
        InstanceSummary forward;
        InstanceSummary backward;
        for (qsizetype index{0}; index < rule.steps.size(); ++index)
        {
            forward.add("step", {{"status", rule.steps.at(index)}});
            backward.add("step", {{"status", rule.steps.at(rule.steps.size() - 1 - index)}});
        }
        check(detail::statusText(forward.status()) == rule.instance && backward.status() == forward.status());
        check(forward.report()["status"] == rule.instance);
        check(forward.settled() == (rule.instance == "reused" || rule.instance == "complete"));
    }

    // Times and reasons are listed only when they are known and final.
    const auto combined = [](const QList<Object>& reports)
    {
        InstanceSummary summary;
        for (qsizetype index{0}; index < reports.size(); ++index)
            summary.add("s" + QString::number(index), reports.at(index));
        return summary.report();
    };
    const Object done{{"status", "complete"}, {"fraction", 1}, {"readyMs", 4}, {"startedMs", 5}, {"finishedMs", 9}};
    const Object reused{{"status", "reused"}, {"fraction", 1}, {"readyMs", 2}, {"finishedMs", 3}};
    const Object boom{{"status", "failed"}, {"fraction", 0}, {"finishedMs", 8}, {"reason", "boom"}};
    const Object cancelled{{"status", "cancelled"}};
    const Object skipped{{"status", "skipped"}, {"reason", "Upstream step failed."}};
    const Object waiting{{"status", "waiting"}};
    check(combined({waiting}) == Object{{"status", "waiting"}, {"fraction", 0}});
    check(combined({done, reused}) ==
          Object{{"status", "complete"}, {"fraction", 1}, {"readyMs", 2}, {"startedMs", 5}, {"finishedMs", 9}});
    check(combined({done, waiting}) ==
          Object{{"status", "running"}, {"fraction", .5}, {"readyMs", 4}, {"startedMs", 5}});
    check(combined({boom, skipped, boom, cancelled}) ==
          Object{{"status", "failed"}, {"fraction", 0}, {"finishedMs", 8}, {"reason", "s0: boom s2: boom"}});
    check(combined({skipped, reused}) == Object{{"status", "skipped"},
                                                {"fraction", .5},
                                                {"readyMs", 2},
                                                {"finishedMs", 3},
                                                {"reason", "Upstream step failed."}});
    check(combined({skipped, cancelled}) == Object{{"status", "cancelled"}, {"fraction", 0}});
}

static void flattenedGraphOutput()
{
    const auto node = [](const QString& id, const Object& params = {}) {
        return Object{{"id", id}, {"stepType", ref("step")}, {"algorithm", ref("native")}, {"params", params}};
    };
    const auto marked = [](const QString& id, const QString& port) {
        return Object{{"node", id}, {"port", port}, {"marker", "retained"}};
    };
    const auto wire = [](const Object& from, const Object& to, const QString& note) {
        return Object{{"from", from}, {"to", to}, {"note", note}};
    };
    Object annotated{node("one", {{"gain", 1}, {"other", 2}})};
    annotated["label"] = "First";
    const Object body{{"schemaVersion", graphSchemaVersion},
                      {"id", "body"},
                      {"nodes", Array{annotated, node("two")}},
                      {"edges", Array{wire(marked("one", "n"), marked("two", "x"), "inner"),
                                      wire(endpoint("gone", "n"), endpoint("two", "y"), "unknown step")}}};
    const Object definition{{"componentVersion", 1},
                            {"id", "duo"},
                            {"version", 1},
                            {"title", "Duo"},
                            {"graph", body},
                            {"inputs", Array{Object{{"id", "in"}, {"node", "one"}, {"port", "x"}}}},
                            {"outputs", Array{Object{{"id", "out"}, {"node", "two"}, {"port", "n"}}}},
                            {"controls", Array{Object{{"id", "level"}, {"node", "one"}, {"param", "gain"}}}}};
    Object untitled{definition};
    untitled["title"] = " ";
    const QString longId{QString(79, 'i')};
    const Object graph{{"schemaVersion", graphSchemaVersion},
                       {"id", "flat"},
                       {"future", "retained"},
                       {"nodes", Array{node("source"), instanceNode(untitled, "broken"),
                                       instanceNode(definition, "tool", {{"level", 7}}),
                                       instanceNode(definition, "tool", {{"level", 8}}), node("tool.two"),
                                       node("source"), instanceNode(definition, longId)}},
                       {"edges", Array{wire(marked("source", "n"), marked("tool", "in"), "into"),
                                       wire(marked("tool", "out"), marked(longId, "in"), "between"),
                                       wire(marked("tool", "ghost"), marked(longId, "lost"), "both unknown"),
                                       wire(marked("source", "n"), marked("tool", "phantom"), "unknown input"),
                                       wire(marked("tool", "ghost"), marked("source", "x"), "unknown again"),
                                       wire(marked("source", "n"), marked("broken", "in"), "unusable"),
                                       Object{{"to", marked("source", "x")}},
                                       wire(marked(longId, "out"), marked("source", "x"), "out of")}}};

    // instance.node is too long here, so the step ID is "c." and 40 digits of the SHA-256 of "<instance>\n<node>".
    const QString longOne{"c.0f0f378236147b9b55bbd60733002ced17fcb15d"};
    const QString longTwo{"c.581cc28df3055d23c2a3046d3a9eec962699337a"};
    const auto step = [&](const QString& id, const Object& params)
    {
        Object inner{annotated};
        inner["id"] = id;
        inner["params"] = params;
        return inner;
    };
    const auto innerWires = [&](const QString& one, const QString& two, const QString& gone)
    {
        return Array{wire(marked(one, "n"), marked(two, "x"), "inner"),
                     wire(endpoint(gone, "n"), endpoint(two, "y"), "unknown step")};
    };
    // Inner wires come first. An outer endpoint on an instance becomes a plain inner endpoint without its extra keys.
    Array edges = innerWires("tool.one", "tool.two", "tool.gone");
    for (const QJsonValue inner : innerWires(longOne, longTwo, longId + ".gone"))
        edges.append(inner);
    edges.append(wire(marked("source", "n"), endpoint("tool.one", "x"), "into"));
    edges.append(wire(endpoint("tool.two", "n"), endpoint(longOne, "x"), "between"));
    edges.append(wire(marked("source", "n"), marked("broken", "in"), "unusable"));
    edges.append(wire(endpoint(longTwo, "n"), marked("source", "x"), "out of"));
    const Object flat{
        {"schemaVersion", graphSchemaVersion},
        {"id", "flat"},
        {"future", "retained"},
        {"nodes", Array{node("source"), step("tool.one", {{"gain", 7}, {"other", 2}}), node("tool.two"),
                        node("tool.two"), node("source"), step(longOne, {{"gain", 1}, {"other", 2}}), node(longTwo)}},
        {"edges", edges}};
    const Object scopes{{"tool.one", Object{{"instance", "tool"}, {"node", "one"}}},
                        {"tool.two", Object{{"instance", "tool"}, {"node", "two"}}},
                        {longOne, Object{{"instance", longId}, {"node", "one"}}},
                        {longTwo, Object{{"instance", longId}, {"node", "two"}}}};
    const Array issues{"broken: Expected a version-1 component with a valid ID, version and title.",
                       "Node ID tool.two collides with a step of component tool.",
                       "tool: Duplicate node ID.",
                       "tool has no output ghost.",
                       longId + " has no input lost.",
                       "tool has no input phantom."};
    const Object result{flattened(graph)};
    check(result["graph"].toObject()["nodes"] == flat["nodes"]);
    check(result["graph"].toObject()["edges"] == flat["edges"]);
    check(result["scopes"] == scopes);
    check(result["issues"] == issues);
    check(result == Object{{"graph", flat}, {"scopes", scopes}, {"issues", issues}});
}

static void componentExpansionKeepsConnections()
{
    const Object project{readProject(readFile(QString(FIXTURES) + "/../../examples/component.project.json"))};
    Object graph{project.value("graphs").toArray().first().toObject()};
    const auto marked = [](const QString& id, const QString& port, const QString& marker) {
        return Object{{"node", id}, {"port", port}, {"marker", marker}};
    };
    const Object sentinel{{"previous", "mapping"}};
    const auto reject = [&](const Object& invalid, const QString& expected)
    {
        const Object before{invalid};
        Object ids{sentinel};
        QString issue;
        try
        {
            expanded(invalid, "tool", &ids);
        }
        catch (const std::runtime_error& error)
        {
            issue = QString::fromUtf8(error.what());
        }
        check(issue.contains(expected) && invalid == before && ids == sentinel);
    };
    const Object source{findNode(graph, "source")};
    const Object tool{findNode(graph, "tool")};
    const Object inlet{{"from", marked("source", "number", "outer-source")},
                       {"to", marked("tool", "number", "outer-input")},
                       {"annotation", "inlet"}};

    Object invalid{graph};
    invalid["edges"] = Array{Object{{"from", inlet.value("from")}, {"to", endpoint("tool", "ghost")}}};
    reject(invalid, "tool has no exposed input ghost");
    Object sink{source};
    sink["id"] = "first";
    invalid["nodes"] = Array{source, tool, sink};
    invalid["edges"] = Array{inlet, Object{{"from", endpoint("tool", "ghost")}, {"to", endpoint("first", "number")}}};
    reject(invalid, "tool has no exposed output ghost");

    Object definition{tool.value("component").toObject()};
    Object body{definition.value("graph").toObject()};
    const Object inner{{"from", marked("first", "number", "body-source")},
                       {"to", marked("second", "number", "body-sink")},
                       {"annotation", "inner"}};
    body["edges"] = Array{Object{{"from", endpoint("lost", "number")}, {"to", inner.value("to")}}};
    definition["graph"] = body;
    invalid["nodes"] = Array{source, instanceNode(definition, "tool")};
    invalid["edges"] = Array{inlet};
    reject(invalid, "unknown component step lost");
    Array repeated = body.value("nodes").toArray();
    repeated.append(repeated.first().toObject());
    body["edges"] = Array{inner};
    body["nodes"] = repeated;
    definition["graph"] = body;
    invalid["nodes"] = Array{source, instanceNode(definition, "tool")};
    reject(invalid, "duplicate component step first");

    repeated.removeLast();
    body["nodes"] = repeated;
    definition["graph"] = body;
    Array outputs = definition.value("outputs").toArray();
    outputs.append(Object{{"id", "alternate"}, {"node", "second"}, {"port", "number"}});
    definition["outputs"] = outputs;
    graph["nodes"] = Array{source, instanceNode(definition, "tool", {{"first-factor", 5}}), sink};
    const Object outlet{{"from", marked("tool", "alternate", "outer-output")},
                        {"to", marked("first", "number", "outer-sink")},
                        {"annotation", "outlet"}};
    graph["edges"] = Array{inlet, outlet};
    Object ids{sentinel};
    const Object open{expanded(graph, "tool", &ids)};
    check(ids == Object{{"first", "first-2"}, {"second", "second"}});
    check(findNode(open, "first-2").value("params").toObject().value("factor") == 5 && findNode(open, "first") == sink);
    Object expectedInner{inner};
    expectedInner["from"] = marked("first-2", "number", "body-source");
    Object expectedInlet{inlet};
    expectedInlet["to"] = marked("first-2", "number", "outer-input");
    Object expectedOutlet{outlet};
    expectedOutlet["from"] = marked("second", "number", "outer-output");
    check(open.value("edges") == Array{expectedInner, expectedInlet, expectedOutlet});

    const QStringList chosen{"first-2", "second"};
    const Registry unavailable;
    const Object choice{{"inputs", Array{Object{{"id", "number"}, {"node", "first-2"}, {"port", "number"}}}},
                        {"outputs", Array{Object{{"id", "alternate"}, {"node", "second"}, {"port", "number"}}}}};
    const Object rebuilt{makeComponent(open, unavailable, chosen, "roundtrip", "Round trip", choice)};
    const Object packed{collapsed(open, chosen, rebuilt, "tool")};
    check(packed.value("edges") == Array{inlet, outlet} && expanded(packed, "tool") == open);
}

static void componentCollapseRejectsNewCycles()
{
    const Object sample{readProject(readFile(QString(FIXTURES) + "/../../examples/component.project.json"))};
    const Object graph{expanded(sample.value("graphs").toArray().first().toObject(), "tool")};
    const Registry unavailable;
    const QStringList separated{"source", "second"};
    const Object separatedChoice{{"inputs", Array{Object{{"id", "input"}, {"node", "second"}, {"port", "number"}}}},
                                 {"outputs", Array{Object{{"id", "output"}, {"node", "source"}, {"port", "number"}}}}};
    const Object split{makeComponent(graph, unavailable, separated, "split", "Split", separatedChoice)};
    for (const QString& id : {QString{"pack"}, QString{"source"}})
    {
        QString issue;
        try
        {
            collapsed(graph, separated, split, id);
        }
        catch (const std::runtime_error& error)
        {
            issue = QString::fromUtf8(error.what());
        }
        check(issue.contains("cycle") && issue.contains(id));
    }

    Object disconnected{graph};
    disconnected["edges"] = Array{Object{{"from", endpoint("source", "number")}, {"to", endpoint("first", "number")}}};
    check(isInstance(findNode(collapsed(disconnected, separated, split, "pack"), "pack")));

    Object unrelated{graph};
    Object extra{findNode(graph, "source")};
    extra["id"] = "other";
    Array nodes = unrelated.value("nodes").toArray();
    nodes.append(extra);
    unrelated["nodes"] = nodes;
    const Object selfEdge{{"from", endpoint("other", "number")}, {"to", endpoint("other", "number")}};
    Array edges = unrelated.value("edges").toArray();
    edges.append(selfEdge);
    unrelated["edges"] = edges;
    const Object definition{
        findNode(sample.value("graphs").toArray().first().toObject(), "tool").value("component").toObject()};
    const Object adjacent{collapsed(unrelated, {"first", "second"}, definition, "pack")};
    check(isInstance(findNode(adjacent, "pack")) && adjacent.value("edges").toArray().contains(selfEdge));
}

static void instanceStepTypeIsReserved()
{
    check(throws(
        []
        {
            Registry reserved;
            reserved.add({"smartflow.component"});
        }));
}

/// @brief A graph of plain steps, and the same graph with two of them packed into one component.
class PackedGraph
{
  public:
    PackedGraph();
    void candidatesBecomeAComponent() const;
    void instanceShowsItsInterface() const;
    void instanceReportsItsSteps() const;
    void exposedPortsFeedPreviews() const;
    void controlsReplaceSavedParameters() const;
    void changedStepsNeedANewPlan() const;
    void controlValuesAreChecked() const;
    void unusableInstancesStayLoadable() const;
    void expandingRestoresTheSteps() const;
    void instancesOfOneComponentRunTogether() const;
    void innerStepsAreCachedOneByOne() const;
    void failedStepFailsItsInstance() const;
    void misfitsAreRefused() const;
    void unregisteredStepIsNamedWithItsInstance() const;
    void longInstanceIdKeepsStepIdsUnique() const;
    void projectKeepsComponents() const;
    void projectKeepsWideComponentVersions() const;
    void projectKeepsGraphsAndViewValues() const;

  private:
    static Object node(QString id, QString stepType, QString method, Object params = {});
    static Object wire(QString from, QString out, QString to, QString in);
    static Object withParams(Object g, QString id, Object params);
    static QJsonValue sink(const Object& run);
    // A candidate row of the steps "a1" and "p".
    Object row(QString section, QString id) const;
    // The component with an instance of itself inside.
    Object nestedComponent() const;

    const std::atomic_bool stop{false};
    std::atomic_int sums{0}; // calls of the method "sum"
    Registry r;
    Object graph; // src -> a1 -> p -> sink
    Object rows;
    Object choice; // the rows with the control exposed
    Object tool;   // the component made of "a1" and "p"
    Object packed; // the graph with the instance "tool" in their place
    Object instance;
    Object tuned; // the packed graph with another control value
};

Object PackedGraph::node(QString id, QString stepType, QString method, Object params)
{
    return Object{{"id", id}, {"stepType", ref(stepType)}, {"algorithm", ref(method)}, {"params", params}};
}

Object PackedGraph::wire(QString from, QString out, QString to, QString in)
{
    return Object{{"from", endpoint(from, out)}, {"to", endpoint(to, in)}};
}

Object PackedGraph::withParams(Object g, QString id, Object params)
{
    auto nodes = g["nodes"].toArray();
    for (int i{0}; i < nodes.size(); ++i)
    {
        auto n{nodes[i].toObject()};
        if (n["id"] == id)
        {
            n["params"] = params;
            nodes[i] = n;
        }
    }
    g["nodes"] = nodes;
    return g;
}

QJsonValue PackedGraph::sink(const Object& run)
{
    return run["outputs"].toObject().value("sink");
}

Object PackedGraph::row(QString section, QString id) const
{
    for (auto v : rows[section].toArray())
        if (v.toObject()["id"] == id)
            return v.toObject();
    return Object{};
}

Object PackedGraph::nestedComponent() const
{
    auto body{tool["graph"].toObject()};
    auto bodyNodes = body["nodes"].toArray();
    bodyNodes.append(instanceNode(tool, "again"));
    body["nodes"] = bodyNodes;
    Object nested{tool};
    nested["graph"] = body;
    return nested;
}

PackedGraph::PackedGraph()
{
    const QList<Port> numberOut{{"out", "number"}};
    const Method constant{"const", "Constant", {{"value", "Value", Number{1, -100, 100}}}, [](const Invocation& c) {
                              return c.params["value"];
                          }};
    r.add({"num", "Number", {}, {{"n", "number"}}, {constant}});
    auto sumInputs{[](const Invocation& c) -> QJsonValue
                   { return c.inputs["a"].toDouble() + c.inputs["b"].toDouble() + c.params["extra"].toDouble(); }};
    auto countedSum{[this, sumInputs](const Invocation& c) -> QJsonValue
                    {
                        ++sums;
                        return sumInputs(c);
                    }};
    const Method sum{"sum", "Sum", {{"extra", {}, Number{0, 0, 50}}}, countedSum, sumInputs, {true}};
    r.add({"add", "Add", {{"a", "number"}, {"b", "number", true}}, numberOut, {sum}});
    auto calc{[](const Invocation& c) -> QJsonValue
              {
                  double x{c.inputs["x"].toDouble()};
                  c.publish(Object{{"double", x}, {"half", x / 4}});
                  return Object{{"double", x * 2}, {"half", x / 2}};
              }};
    r.add({"pair", "Pair", {{"x", "number"}}, {{"double", "number"}, {"half", "number"}}, {plainMethod("calc", calc)}});
    auto boom{[](const Invocation&) -> QJsonValue { throw std::runtime_error("boom"); }};
    r.add({"bad", "Bad", {{"x", "number"}}, numberOut, {plainMethod("boom", boom)}});
    graph =
        Object{{"schemaVersion", 2},
               {"id", "g"},
               {"nodes", Array{node("src", "num", "const", {{"value", 3}}), node("a1", "add", "sum", {{"extra", 1}}),
                               node("p", "pair", "calc"), node("sink", "add", "sum")}},
               {"edges", Array{wire("src", "n", "a1", "a"), wire("a1", "out", "p", "x"),
                               wire("p", "double", "sink", "a"), wire("p", "half", "sink", "b")}}};
    rows = componentCandidates(graph, r, {"a1", "p"});
    choice = rows;
    Object control{row("controls", "extra")};
    control["exposed"] = true;
    choice["controls"] = Array{control};
    tool = makeComponent(graph, r, {"a1", "p"}, "scale-pair", " Scale pair ", choice);
    packed = collapsed(graph, {"a1", "p"}, tool, "tool");
    instance = findNode(packed, "tool");
    tuned = withParams(packed, "tool", {{"extra", 5}});
}

void PackedGraph::candidatesBecomeAComponent() const
{
    // The chosen steps offer their open inputs, their outputs and their parameters.
    check(rows["inputs"].toArray().size() == 2 && rows["outputs"].toArray().size() == 3 &&
          rows["controls"].toArray().size() == 1);
    check(row("inputs", "a").value("required") == true && row("inputs", "b").value("required") == false);
    check(row("inputs", "a").value("node") == "a1" && row("inputs", "a").value("schema") == "number");
    check(row("outputs", "double").value("required") == true && row("outputs", "half").value("exposed") == true);
    check(row("outputs", "out").value("exposed") == false && row("controls", "extra").value("exposed") == false);
    const Component model{Component::fromGraph(graph, r, {"a1", "p"}, "scale-pair", " Scale pair ", choice)};
    check(model.definition() == tool);
    check(componentIssue(tool).isEmpty() && tool["title"] == "Scale pair" && tool["version"] == 1);
    check(tool["inputs"].toArray().size() == 2 && tool["outputs"].toArray().size() == 2 &&
          tool["controls"].toArray().size() == 1);
    check(tool["graph"].toObject()["nodes"].toArray().size() == 2 &&
          tool["graph"].toObject()["edges"].toArray().size() == 1);

    // One instance replaces the steps, keeps the wiring and runs to the same result.
    check(model.collapse(graph, {"a1", "p"}, "tool") == packed);
    check(packed["nodes"].toArray().size() == 3 && packed["edges"].toArray().size() == 3 &&
          validate(packed, r).isEmpty() && structureIssue(packed).isEmpty());
}

void PackedGraph::instanceShowsItsInterface() const
{
    check(isInstance(instance) && !isInstance(findNode(packed, "sink")) && instance["component"] == tool &&
          instance["algorithm"] == ref("scale-pair"));
    const std::optional<Step> shown{stepOf(r, instance)};
    check(shown && shown->title == "Scale pair" && portNames(shown->inputs) == QStringList({"a", "b"}) &&
          portNames(shown->outputs) == QStringList({"double", "half"}));
    check(!findPort(shown->inputs, "a")->optional && findPort(shown->inputs, "b")->optional &&
          findPort(shown->outputs, "half")->type == "number");
    // The control takes its range from the step and its default from the value saved in the component.
    const std::optional<Method> controls{methodOf(r, instance)};
    check(controls && controls->parameters.size() == 1);
    const Parameter& extra{controls->parameters.first()};
    const Number range{std::get<Number>(extra.kind)};
    check(extra.name == "extra" && extra.label == "extra" && range.defaultValue == 1 && range.max == 50);
    check(stepOf(r, findNode(packed, "sink"))->id == "add" && methodOf(r, findNode(packed, "sink"))->id == "sum");
}

void PackedGraph::instanceReportsItsSteps() const
{
    const Object plain{execute(graph, r, {}, stop)};
    check(plain["phase"] == "complete" && sink(plain) == 10 && plain["scopes"].toObject().isEmpty());

    QList<Object> seen;
    ExecutionPlanCache plans;
    const ExecutionPlan packedPlan{plans.prepare(packed, r)};
    check(packedPlan.diagnostics().isEmpty());
    const Object run{packedPlan.run({}, stop, [&](Object s) { seen << s; })};
    const auto values{run["values"].toObject()};
    check(run["phase"] == "complete" && sink(run) == 10 && run["outputs"].toObject()["tool"] == 8);
    check(values["tool"] == Object{{"double", 8}, {"half", 2}} && values["tool.p"] == values["tool"]);
    check(status(run, "tool")["status"] == "complete" && status(run, "tool.a1")["status"] == "complete");
    check(status(run, "tool")["fraction"] == 1 && status(run, "tool").contains("finishedMs"));
    check(run["scopes"].toObject()["tool.p"] == Object{{"instance", "tool"}, {"node", "p"}});
    check(run["total"] == 4 && run["completed"] == 4 && run["graph"] == packed);
    check(!seen.isEmpty() && seen.first().value("completed") == 0 && status(seen.first(), "src")["status"] == "ready" &&
          status(seen.first(), "tool")["status"] == "waiting");
    double previousMs{0};
    for (const Object& snapshot : seen)
    {
        check(snapshot["id"] == run["id"] && snapshot["graph"] == packed && snapshot["phase"] == "running" &&
              snapshot["total"] == 4 && snapshot["scopes"] == run["scopes"]);
        const double elapsed{snapshot["elapsedMs"].toDouble()};
        check(elapsed >= previousMs && elapsed <= run["elapsedMs"].toDouble());
        previousMs = elapsed;
        const Object group{status(snapshot, "tool")};
        const Object first{status(snapshot, "tool.a1")};
        const Object last{status(snapshot, "tool.p")};
        check(group["readyMs"] == first["readyMs"] && group["startedMs"] == first["startedMs"] &&
              group["finishedMs"] == last["finishedMs"]);
    }
    Object lastUpdate{seen.last()};
    lastUpdate["phase"] = "complete";
    check(stableReport(lastUpdate) == stableReport(run));
    check(std::any_of(seen.begin(), seen.end(),
                      [](const Object& s) {
                          return status(s, "tool")["preview"] == Object{{"double", 4}, {"half", 1}};
                      }));
    check(!seen.isEmpty() && !seen.first().value("values").toObject().contains("tool.p"));
    check(std::any_of(seen.begin(), seen.end(),
                      [](const Object& s)
                      {
                          return status(s, "tool")["status"] == "running" &&
                                 status(s, "tool.a1")["status"] == "complete" &&
                                 !s["values"].toObject().contains("tool");
                      }));
    // An exposed output whose step has not settled is listed as null in the run's values.
    check(std::any_of(seen.begin(), seen.end(),
                      [](const Object& s)
                      {
                          return status(s, "tool.p")["status"] == "running" &&
                                 s["values"].toObject().contains("tool.p") && s["values"].toObject()["tool.p"].isNull();
                      }));
}

void PackedGraph::exposedPortsFeedPreviews() const
{
    // A non-primary inner port feeds both the component preview alias and its downstream preview.
    Object aliased{tool};
    aliased["outputs"] = Array{Object{{"id", "result"}, {"node", "p"}, {"port", "half"}}};
    Object previewGraph{packed};
    previewGraph["nodes"] = Array{findNode(packed, "src"), instanceNode(aliased, "tool"), findNode(packed, "sink")};
    previewGraph["edges"] = Array{wire("src", "n", "tool", "a"), wire("tool", "result", "sink", "a")};
    for (auto mode : {ExecutionOptions::Sequential, ExecutionOptions::Parallel})
    {
        bool previewSeen{false};
        const Object previewRun{execute(previewGraph, r, {}, stop,
                                        [&](const Object& s)
                                        {
                                            const auto stepValues{s["values"].toObject()};
                                            previewSeen |= status(s, "tool")["preview"] == Object{{"result", 1}} &&
                                                           status(s, "sink")["preview"] == 1 &&
                                                           stepValues.value("tool.p").isNull() &&
                                                           !stepValues.contains("sink");
                                        },
                                        nullptr, {mode, 4})};
        check(previewSeen);
        check(previewRun["values"].toObject()["tool"] == Object{{"result", 2}} && sink(previewRun) == 2 &&
              !status(previewRun, "tool").contains("preview") && !status(previewRun, "sink").contains("preview"));
    }
}

void PackedGraph::controlsReplaceSavedParameters() const
{
    // A control value replaces the parameter saved in the component and is checked like one.
    ExecutionPlanCache plans;
    const ExecutionPlan packedPlan{plans.prepare(packed, r)};
    check(!packedPlan.matches(tuned, r));
    const ExecutionPlan tunedPlan{plans.prepare(tuned, r)};
    for (const ExecutionOptions options : {ExecutionOptions{}, ExecutionOptions{ExecutionOptions::Parallel, 4}})
    {
        const Object adjusted{tunedPlan.run({}, stop, {}, nullptr, options)};
        check(sink(adjusted) == 20 &&
              stableReport(adjusted) == stableReport(execute(tuned, r, {}, stop, {}, nullptr, options)));
    }
    check(validate(withParams(packed, "tool", {{"extra", "five"}}), r).contains("tool: invalid extra."));
    check(validate(withParams(packed, "tool", {{"extra", 51}}), r).contains("tool: invalid extra."));
}

void PackedGraph::changedStepsNeedANewPlan() const
{
    // Keep component identity and wiring while changing the embedded steps.
    ExecutionPlanCache plans;
    const ExecutionPlan packedPlan{plans.prepare(packed, r)};
    Object changedDefinition{tool};
    changedDefinition["graph"] = withParams(tool["graph"].toObject(), "a1", {{"extra", 5}});
    const Object changedBody{collapsed(graph, {"a1", "p"}, changedDefinition, "tool")};
    check(!packedPlan.matches(changedBody, r));
    check(sink(plans.prepare(packed, r).run({}, stop)) == 10);
    check(sink(plans.prepare(changedBody, r).run({}, stop)) == 20);
    Object rewired{changedBody};
    rewired["edges"] = Array{wire("src", "n", "tool", "a"), wire("tool", "half", "sink", "a")};
    check(!plans.prepare(changedBody, r).matches(rewired, r));
    check(sink(plans.prepare(rewired, r).run({}, stop)) == 4 && sink(packedPlan.run({}, stop)) == 10);
}

void PackedGraph::controlValuesAreChecked() const
{
    // Validate the effective control values, just as expanding the instance would.
    for (QJsonValue invalidDefault : {QJsonValue(100), QJsonValue("invalid")})
    {
        Object overrideTool{tool};
        auto overrideBody{tool["graph"].toObject()};
        auto overrideNodes = overrideBody["nodes"].toArray();
        auto inner{overrideNodes[0].toObject()};
        inner["params"] = Object{{"extra", invalidDefault}};
        overrideNodes[0] = inner;
        overrideBody["nodes"] = overrideNodes;
        overrideTool["graph"] = overrideBody;
        Object overridden{packed};
        overridden["nodes"] = Array{findNode(packed, "src"), instanceNode(overrideTool, "tool", {{"extra", 5}}),
                                    findNode(packed, "sink")};
        check(validate(overridden, r).isEmpty() && validate(expanded(overridden, "tool"), r).isEmpty());
        check(sink(execute(overridden, r, {}, stop)) == sink(execute(expanded(overridden, "tool"), r, {}, stop)));
        check(!validate(withParams(overridden, "tool", {}), r).isEmpty());
    }

    Object unknownParams{graph};
    unknownParams = withParams(unknownParams, "a1", {{"extra", 1}, {"future", "retained"}});
    const auto knownControls = componentCandidates(unknownParams, r, {"a1"})["controls"].toArray();
    check(knownControls.size() == 1 && knownControls[0].toObject()["param"] == "extra");
}

void PackedGraph::unusableInstancesStayLoadable() const
{
    // Unknown instance versions and mismatched embedded definitions remain loadable but cannot run.
    for (auto changed : {Object{{"stepType", ref("smartflow.component", 99)}},
                         Object{{"algorithm", ref("scale-pair", 99)}}, Object{{"algorithm", ref("different")}}})
    {
        Object invalid{packed};
        Object badInstance{instance};
        for (auto key : changed.keys())
            badInstance[key] = changed[key];
        invalid["nodes"] = Array{findNode(packed, "src"), badInstance, findNode(packed, "sink")};
        check(readProject(invalid)["graphs"].toArray().first() == invalid);
        check(!validate(invalid, r).isEmpty() && execute(invalid, r, {}, stop)["outputs"].toObject().isEmpty());
        if (changed.contains("algorithm"))
            check(validate(invalid, r).contains("tool: component method does not match its embedded definition."));
    }
    // Every exposed target must exist in the registered body's interface, including unused outputs.
    for (QString section : {"inputs", "outputs", "controls"})
    {
        Object invalidComponent{tool};
        auto entries = invalidComponent[section].toArray();
        auto exposed{entries[0].toObject()};
        exposed[section == "controls" ? "param" : "port"] = "missing";
        entries[0] = exposed;
        invalidComponent[section] = entries;
        Object invalid{packed};
        invalid["nodes"] = Array{findNode(packed, "src"), instanceNode(invalidComponent, "tool")};
        invalid["edges"] = Array{wire("src", "n", "tool", "a")};
        check(componentIssue(invalidComponent).isEmpty() && !validate(invalid, r).isEmpty());
        const Object rejected{execute(invalid, r, {}, stop)};
        check(rejected["phase"] == "failed" && rejected["outputs"].toObject().isEmpty());
    }
}

void PackedGraph::expandingRestoresTheSteps() const
{
    // Expanding puts the steps back with the control values applied.
    Object ids;
    const Object opened{expanded(tuned, "tool", &ids)};
    check(ids == Object{{"a1", "a1"}, {"p", "p"}} && opened["nodes"].toArray().size() == 4 &&
          opened["edges"].toArray().size() == 4 && validate(opened, r).isEmpty());
    check(findNode(opened, "a1")["params"] == Object{{"extra", 5}} && sink(execute(opened, r, {}, stop)) == 20);
    check(expanded(packed, "tool")["nodes"].toArray() == graph["nodes"].toArray());
    check(throws([&] { expanded(packed, "sink"); }) && throws([&] { expanded(packed, "missing"); }));
}

void PackedGraph::instancesOfOneComponentRunTogether() const
{
    // Two instances of one component run side by side; expanding next to a used ID picks a fresh one.
    const Object twice{{"schemaVersion", 2},
                       {"id", "twice"},
                       {"nodes", Array{node("src", "num", "const", {{"value", 3}}), instanceNode(tool, "one"),
                                       instanceNode(tool, "two", {{"extra", 0}}), node("a1", "add", "sum")}},
                       {"edges", Array{wire("src", "n", "one", "a"), wire("one", "double", "two", "a"),
                                       wire("two", "half", "a1", "a")}}};
    const Object both{execute(twice, r, {}, stop, {}, nullptr, {ExecutionOptions::Parallel, 4})};
    check(both["phase"] == "complete" && both["outputs"].toObject()["a1"] == 4 && both["total"] == 6);
    check(both["values"].toObject()["two"] == Object{{"double", 16}, {"half", 4}});
    Object fresh;
    const Object flatTwo{expanded(twice, "two", &fresh)};
    check(fresh == Object{{"a1", "a1-2"}, {"p", "p"}} && validate(flatTwo, r).isEmpty() &&
          execute(flatTwo, r, {}, stop)["outputs"].toObject()["a1"] == 4);
}

void PackedGraph::innerStepsAreCachedOneByOne() const
{
    // Steps inside an instance are cached one by one.
    Cache cache;
    execute(packed, r, {}, stop, {}, &cache);
    const Object again{execute(packed, r, {}, stop, {}, &cache)};
    check(sums == 2 && status(again, "tool")["status"] == "reused" && sink(again) == 10);
    const Object retuned{execute(tuned, r, {}, stop, {}, &cache)};
    check(sums == 4 && status(retuned, "src")["status"] == "reused" &&
          status(retuned, "tool")["status"] == "complete" && sink(retuned) == 20);
}

void PackedGraph::failedStepFailsItsInstance() const
{
    // A failure inside an instance fails it, keeps its settled outputs and skips what depends on the rest.
    const Object fragile{{"componentVersion", 1},
                         {"id", "fragile"},
                         {"version", 2},
                         {"title", "Fragile"},
                         {"graph", Object{{"schemaVersion", 2},
                                          {"id", "body"},
                                          {"nodes", Array{node("ok", "add", "sum"), node("x", "bad", "boom")}},
                                          {"edges", Array{}}}},
                         {"inputs", Array{Object{{"id", "in"}, {"node", "ok"}, {"port", "a"}},
                                          Object{{"id", "bad"}, {"node", "x"}, {"port", "x"}}}},
                         {"outputs", Array{Object{{"id", "sum"}, {"node", "ok"}, {"port", "out"}},
                                           Object{{"id", "out"}, {"node", "x"}, {"port", "out"}}}}};
    check(componentIssue(fragile).isEmpty());
    const Object broken{{"schemaVersion", 2},
                        {"id", "broken"},
                        {"nodes", Array{node("src", "num", "const", {{"value", 3}}), instanceNode(fragile, "f"),
                                        node("after", "add", "sum"), node("side", "add", "sum")}},
                        {"edges", Array{wire("src", "n", "f", "in"), wire("src", "n", "f", "bad"),
                                        wire("f", "out", "after", "a"), wire("f", "sum", "side", "a")}}};
    const ExecutionPlan fragilePlan{broken, r};
    for (auto mode : {ExecutionOptions::Sequential, ExecutionOptions::Parallel})
    {
        const Object failed{execute(broken, r, {}, stop, {}, nullptr, {mode, 4})};
        check(stableReport(failed) == stableReport(fragilePlan.run({}, stop, {}, nullptr, {mode, 4})));
        check(fragilePlan.diagnostics().isEmpty());
        check(failed["phase"] == "failed" && status(failed, "f")["status"] == "failed" &&
              status(failed, "f")["reason"] == "x: boom" && status(failed, "after")["status"] == "skipped");
        check(failed["diagnostics"].toArray().contains("f / x: boom") && failed["outputs"].toObject()["side"] == 3 &&
              failed["values"].toObject()["f"] == Object{{"sum", 3}});
        check(!failed["values"].toObject().contains("f.x"));
    }
    // A failed exposed producer never settles, so it stays null.
    Object lastFailure;
    const Object observedFailure{execute(broken, r, {}, stop, [&](const Object& update) { lastFailure = update; })};
    check(lastFailure["phase"] == "running" && lastFailure.value("diagnostics") == Array{"f / x: boom"});
    lastFailure["phase"] = "failed";
    check(stableReport(lastFailure) == stableReport(observedFailure));
    check(observedFailure["values"].toObject().contains("f.x") && observedFailure["values"].toObject()["f.x"].isNull());
}

void PackedGraph::misfitsAreRefused() const
{
    // What does not fit is refused, and the reason names the place.
    const Object nested{nestedComponent()};
    check(componentIssue(nested).contains("another component"));
    Object holder{withParams(packed, "none", {})};
    auto held = holder["nodes"].toArray();
    held[1] = instanceNode(nested, "tool");
    holder["nodes"] = held;
    check(validate(holder, r).value(0).startsWith("tool: ") && execute(holder, r, {}, stop)["phase"] == "failed");
    Object doubled{tool};
    doubled["inputs"] =
        Array{Object{{"id", "a"}, {"node", "a1"}, {"port", "a"}}, Object{{"id", "a"}, {"node", "a1"}, {"port", "b"}}};
    check(componentIssue(doubled) == "Duplicate component input a.");
    doubled["inputs"] = Array{Object{{"id", "x"}, {"node", "p"}, {"port", "x"}}};
    check(componentIssue(doubled).contains("already connected inside"));
    doubled["inputs"] = Array{Object{{"id", "x"}, {"node", "gone"}, {"port", "x"}}};
    check(!componentIssue(doubled).isEmpty());
    Object closed{componentCandidates(graph, r, {"p"})};
    auto shut{closed["inputs"].toArray()[0].toObject()};
    shut["exposed"] = false;
    closed["inputs"] = Array{shut};
    check(throws([&] { makeComponent(graph, r, {"p"}, "shut", "Shut", closed); }));
    Object partial{choice};
    partial["outputs"] = Array{row("outputs", "double")};
    const Object narrow{makeComponent(graph, r, {"a1", "p"}, "narrow", "Narrow", partial)};
    check(throws([&] { collapsed(graph, {"a1", "p"}, narrow, "tool"); }));
    check(throws(
              [&] {
                  collapsed(graph, {"a1", "p"}, tool, "sink");
              }) &&
          throws([&] { collapsed(graph, {}, tool, "tool"); }));
    Object crowded{packed};
    auto crowd = crowded["nodes"].toArray();
    crowd.append(node("tool.a1", "num", "const"));
    crowded["nodes"] = crowd;
    check(validate(crowded, r).join(" ").contains("collides"));
    Object loose{packed};
    loose["edges"] = Array{wire("tool", "double", "sink", "a")};
    check(validate(loose, r) == QStringList{"tool: connect input a."});
    check(wireIssue(packed, r, endpoint("sink", "out"), endpoint("tool", "b")).contains("cycle"));
    check(wireIssue(packed, r, endpoint("src", "n"), endpoint("tool", "b")).isEmpty());
    check(!wireIssue(packed, r, endpoint("tool", "out"), endpoint("sink", "b")).isEmpty());
}

void PackedGraph::unregisteredStepIsNamedWithItsInstance() const
{
    // A step that is not registered here is named with its instance; the graph stays loadable.
    Object foreign{tool};
    auto foreignBody{tool["graph"].toObject()};
    foreignBody["nodes"] = Array{node("a1", "add", "sum"), node("p", "gone", "calc")};
    foreign["graph"] = foreignBody;
    Object away{packed};
    away["nodes"] = Array{findNode(packed, "src"), instanceNode(foreign, "tool"), findNode(packed, "sink")};
    check(componentIssue(foreign).isEmpty() && structureIssue(away).isEmpty());
    check(validate(away, r).contains("tool / p: missing step type gone@1") &&
          execute(away, r, {}, stop)["phase"] == "failed");
    check(findPort(stepOf(r, findNode(away, "tool"))->outputs, "double")->type.isEmpty());
}

void PackedGraph::longInstanceIdKeepsStepIdsUnique() const
{
    // A long instance ID still gives every step an ID of its own.
    const QString longId{QString(79, 'i')};
    const Object lengthy{execute(collapsed(graph, {"a1", "p"}, tool, longId), r, {}, stop)};
    const auto scopes{lengthy["scopes"].toObject()};
    check(sink(lengthy) == 10 && scopes.size() == 2 && scopes.keys()[0].startsWith("c.") &&
          scopes.keys()[0].size() == 42 && scopes.begin().value().toObject()["instance"] == longId &&
          status(lengthy, longId)["status"] == "complete");
}

void PackedGraph::projectKeepsComponents() const
{
    // The project keeps a library of components, several graphs and extra view values per graph.
    const Object project{readProject(packed)};
    const Object stocked{withComponent(project, tool)};
    check(stocked["components"].toArray() == Array{tool} && withComponent(stocked, tool) == stocked &&
          projectIssue(stocked).isEmpty() && readProject(stocked) == stocked);
    Object other{tool};
    other["title"] = "Other";
    const Object nested{nestedComponent()};
    check(throws([&] { withComponent(stocked, other); }) && throws([&] { withComponent(stocked, nested); }));
    other["version"] = 2;
    const Object larger{withComponent(stocked, other)};
    check(larger["components"].toArray().size() == 2 && throws([&] { withoutComponent(larger, "scale-pair", 1); }) &&
          withoutComponent(larger, "scale-pair", 2)["components"].toArray() == Array{tool} &&
          withoutComponent(larger, "missing", 1) == larger);
}

void PackedGraph::projectKeepsWideComponentVersions() const
{
    constexpr qint64 wideVersion{9'007'199'254'740'993};
    Object wideDefinition{tool};
    wideDefinition["version"] = wideVersion;
    const Component wide{wideDefinition};
    const Object wideGraph{wide.collapse(graph, {"a1", "p"}, "tool")};
    const Object wideNode{findNode(wideGraph, "tool")};
    check(wideNode["algorithm"].toObject()["version"].toInteger() == wideVersion);
    check(methodOf(r, wideNode)->version == wideVersion);
    check(validate(wideGraph, r).isEmpty() && sink(execute(wideGraph, r, {}, stop)) == 10);
    Project library{wideGraph};
    library.addComponent(wide);
    Object nextVersion{wideDefinition};
    nextVersion["version"] = wideVersion + 1;
    library.addComponent(Component{nextVersion});
    const Object beforeRefusal{library.data()};
    wideDefinition["title"] = "Conflict";
    QString refusal;
    try
    {
        library.addComponent(Component{wideDefinition});
    }
    catch (const std::exception& error)
    {
        refusal = QString::fromUtf8(error.what());
    }
    check(refusal.contains(QString::number(wideVersion)) && library.data() == beforeRefusal);
}

void PackedGraph::projectKeepsGraphsAndViewValues() const
{
    const Object stocked{withComponent(readProject(packed), tool)};
    Object second{graph};
    second["id"] = "second";
    const Object two{withGraph(stocked, second)};
    check(graphIds(two) == QStringList({"g", "second"}) && activeGraph(two) == "second" &&
          workspaceOf(two)["graph"] == second && throws([&] { withGraph(two, second); }) &&
          throws([&] { withGraph(two, Object{}); }));
    const Object noted{withViewValue(two, "use", Object{{"mode", "use"}})};
    check(viewValue(noted, "use") == Object{{"mode", "use"}} && viewValue(noted, "use", "g").isUndefined());
    check(viewValue(withWorkspace(noted, workspaceOf(noted)), "use") == Object{{"mode", "use"}});
    check(viewValue(readProject(noted), "use") == Object{{"mode", "use"}});
    check(viewValue(withViewValue(noted, "use", QJsonValue::Undefined), "use").isUndefined());
    check(throws([&] { withViewValue(noted, "positions", 1); }) &&
          throws([&] { withViewValue(noted, "use", 1, "missing"); }));
    const Object one{withoutGraph(noted, "second")};
    check(graphIds(one) == QStringList{"g"} && activeGraph(one) == "g" &&
          !one["workspace"].toObject()["graphs"].toObject().contains("second"));
    check(throws([&] { withoutGraph(one, "g"); }) && throws([&] { withoutGraph(one, "missing"); }));
    check(activeGraph(withoutGraph(withActiveGraph(two, "g"), "second")) == "g" &&
          activeGraph(withoutGraph(two, "g")) == "second");
}

void componentTests()
{
    instanceSummary();
    flattenedGraphOutput();
    componentExpansionKeepsConnections();
    componentCollapseRejectsNewCycles();
    instanceStepTypeIsReserved();
    // Every test builds its own graphs and registry.
    PackedGraph{}.candidatesBecomeAComponent();
    PackedGraph{}.instanceShowsItsInterface();
    PackedGraph{}.instanceReportsItsSteps();
    PackedGraph{}.exposedPortsFeedPreviews();
    PackedGraph{}.controlsReplaceSavedParameters();
    PackedGraph{}.changedStepsNeedANewPlan();
    PackedGraph{}.controlValuesAreChecked();
    PackedGraph{}.unusableInstancesStayLoadable();
    PackedGraph{}.expandingRestoresTheSteps();
    PackedGraph{}.instancesOfOneComponentRunTogether();
    PackedGraph{}.innerStepsAreCachedOneByOne();
    PackedGraph{}.failedStepFailsItsInstance();
    PackedGraph{}.misfitsAreRefused();
    PackedGraph{}.unregisteredStepIsNamedWithItsInstance();
    PackedGraph{}.longInstanceIdKeepsStepIdsUnique();
    PackedGraph{}.projectKeepsComponents();
    PackedGraph{}.projectKeepsWideComponentVersions();
    PackedGraph{}.projectKeepsGraphsAndViewValues();
}
