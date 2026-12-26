#include "../src/flow/graphView.h"
#include "../src/flow/execution/resultCache.h"
#include "../src/flow/execution/runnerReport.h"
#include <smartflow/component.h>
#include <smartflow/componentStorage.h>
#include <smartflow/workspaceData.h>
#include <smartflow/runner.h>
#include <smartflow/graphData.h>
#include <smartflow/validation.h>
#include <smartflow/project.h>
#include <smartflow/stepRegistry.h>
#include <QFile>
#include <QJsonDocument>
#include <QSemaphore>
#include <QTemporaryDir>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <future>
#include <limits>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <utility>
using namespace smartflow;

static void checkAt(bool b, int line)
{
    if (!b)
    {
        std::fprintf(stderr, "Core invariant failed at line %d\n", line);
        throw std::runtime_error("Core invariant failed");
    }
}

#define check(...) checkAt((__VA_ARGS__), __LINE__)

template <typename F> static bool throws(F action)
{
    try
    {
        action();
    }
    catch (const std::exception&)
    {
        return true;
    }
    return false;
}

// A method without a title or parameters.
static Method plainMethod(QString id, Operation run, Operation preview = {})
{
    return {id, {}, {}, run, preview};
}

static Method reentrantMethod(QString id, Operation run, Operation preview = {})
{
    Method method{plainMethod(id, run, preview)};
    method.execution.reentrant = true;
    return method;
}

static void graphTypes()
{
    constexpr qint64 version{9'007'199'254'740'993};
    const Object stepType{{"id", "unknown-step-type"}, {"version", version}, {"extra", "retained"}};
    const Object method{{"id", "unknown-method"}, {"version", version + 1}};
    const Object first{{"id", "first"}, {"stepType", stepType}, {"algorithm", method}, {"params", Object{}}};
    Object duplicate{first};
    duplicate["extra"] = true;
    const Object from{endpoint("first", "out")};
    const Object to{endpoint("other", "in")};
    const Object connection{{"from", from}, {"to", to}, {"extra", "retained"}};
    const Object graph{
        {"schemaVersion", 2}, {"id", "typed"}, {"nodes", Array{first, duplicate}}, {"edges", Array{connection}}};
    check(structureIssue(graph).isEmpty());
    check(findNode(graph, "first") == first && findNode(graph, "other").isEmpty());
    const detail::GraphView view{graph};
    const detail::NodeView* found{view.findNode({"first"})};
    check(found && found->json() == first && !view.findNode({"other"}));
    check(view.structureIssue().isEmpty() && view.nodes().size() == 2 && view.nodes().last().json() == duplicate);
    const detail::GraphEdge edge{detail::GraphEdge::fromJson(connection)};
    check(endpoint(edge.from.node.value, edge.from.port) == from);
    check(endpoint(edge.to.node.value, edge.to.port) == to);
    const detail::VersionedReference typedStepType{detail::VersionedReference::fromJson(stepType)};
    const detail::VersionedReference typedMethod{detail::VersionedReference::fromJson(method)};
    check(typedStepType.id == stepType["id"] && typedStepType.version == version);
    check(typedMethod.id == method["id"] && typedMethod.version == version + 1);
    check(readProject(graph)["graphs"].toArray().first() == graph);

    Object malformed{graph};
    const Object emptyId{{"id", ""}, {"extra", true}};
    malformed["nodes"] = Array{Object{{"id", 1}}, Object{{"extra", false}}, emptyId};
    check(findNode(malformed, QString{}) == emptyId && findNode(malformed, "1").isEmpty());
    const detail::GraphView malformedView{malformed};
    const detail::NodeView* foundEmpty{malformedView.findNode({QString{}})};
    check(foundEmpty && foundEmpty->json() == emptyId && !malformedView.findNode({"1"}));
    check(malformedView.structureIssue() == structureIssue(malformed));

    malformed = graph;
    malformed["edges"] = Array{Object{{"from", from}, {"to", Object{{"node", "other"}, {"port", 1}}}}};
    check(structureIssue(malformed) == "Invalid connection endpoint.");
    Object badVersion{first};
    badVersion["algorithm"] = Object{{"id", "unknown-method"}, {"version", 1.5}};
    malformed["nodes"] = Array{badVersion};
    check(structureIssue(malformed) == "Invalid node identity, version or parameters.");

    malformed = graph;
    malformed["id"] = "typed\n";
    check(!structureIssue(malformed).isEmpty());
    malformed = graph;
    Object badId{first};
    badId["id"] = "first\n";
    malformed["nodes"] = Array{badId};
    check(!structureIssue(malformed).isEmpty());
}

static void graphViewRoundTrip()
{
    const Object sample{readProject(readFile(QString(FIXTURES) + "/../../examples/component.project.json"))};
    Object graph{sample["graphs"].toArray().first().toObject()};
    auto nodes = graph["nodes"].toArray();
    auto node{nodes.at(1).toObject()};
    auto definition{node["component"].toObject()};
    definition["customDefinition"] = Object{{"notes", "retained"}};
    node["component"] = definition;
    node["customNode"] = Array{1, 2, 3};
    nodes[1] = node;
    graph["nodes"] = nodes;
    auto edges = graph["edges"].toArray();
    auto edge{edges.first().toObject()};
    edge["customEdge"] = true;
    edges[0] = edge;
    graph["edges"] = edges;
    graph["customGraph"] = true;

    const detail::GraphView snapshot{graph};
    graph["nodes"] = Array{};
    const detail::NodeView* tool{snapshot.findNode({"tool"})};
    check(tool && tool->json() == node && tool->params() == node["params"].toObject());
    check(tool->stepType().id == "smartflow.component" && tool->method().id == "scale-twice");
    const detail::GraphView body{tool->json()["component"].toObject()["graph"].toObject()};
    check(body.structureIssue().isEmpty() && body.findNode({"first"}));

    const Object unavailable{readFile(QString(FIXTURES) + "/reference-edited.json")["graph"].toObject()};
    const detail::GraphView unavailableView{unavailable};
    Object project{withGraph(readProject(snapshot.json()), unavailableView.json())};
    project["customProject"] = "retained";
    QTemporaryDir directory;
    check(directory.isValid());
    const QString path{directory.filePath("typed.project.json")};
    writeFile(path, projectForFile(project));
    const Object persisted{readFile(path)};
    check(persisted["projectVersion"] == projectFileVersion);
    check(!findNode(persisted["graphs"].toArray().first().toObject(), "tool").contains("component"));
    const Object reopened{readProject(persisted)};
    check(reopened["customProject"] == "retained" && reopened["components"].toArray() == Array{definition});
    check(reopened["graphs"].toArray() == Array{snapshot.json(), unavailable});
    const Object active{workspaceOf(reopened)};
    check(active["graph"] == unavailable);
    const QStringList issues{validate(active["graph"].toObject(), Registry{})};
    check(std::any_of(issues.begin(), issues.end(),
                      [](const QString& issue) { return issue.contains("missing step type"); }));
}

static void projectViewCoordinateExtensions()
{
    Object sample{readFile(QString(FIXTURES) + "/../../examples/component.project.json")};
    const QString id{activeGraph(sample)};
    const qint64 marker{9'007'199'254'740'993};
    Object state{sample.value("workspace").toObject()};
    Object views{state.value("graphs").toObject()};
    Object view{views.value(id).toObject()};
    const Object viewport{{"x", 30000}, {"y", -30000}, {"scale", 9}, {"marker", marker}};
    view["futureView"] = Object{{"marker", marker}};
    view["viewport"] = viewport;
    view["positions"] = Object{{"source", Object{{"x", -12000}, {"y", 11000}, {"marker", marker}}},
                               {"tool", Object{{"x", "invalid"}, {"marker", marker}}},
                               {"orphan", Object{{"x", 19}, {"y", 23}, {"marker", marker}}}};
    views[id] = view;
    state["graphs"] = views;
    sample["workspace"] = state;
    const Object project{readProject(sample)};
    const Object workspace{workspaceOf(project)};
    check(viewValue(project, "futureView") == view.value("futureView"));
    check(workspace.value("viewport") == Object{{"x", 20000}, {"y", -20000}, {"scale", 2}, {"marker", marker}});
    check(workspace.value("positions") == Object{{"source", Object{{"x", -10000}, {"y", 10000}, {"marker", marker}}},
                                                 {"tool", Object{{"x", 242}, {"y", 20}, {"marker", marker}}}});
    const Object restored{workspaceOf(readProject(sample, false))};
    check(restored.value("viewport") == Object{{"x", 30000}, {"y", -30000}, {"scale", 2}, {"marker", marker}});
    check(restored.value("positions").toObject().value("source") == view.value("positions").toObject().value("source"));

    Object changed{workspace};
    changed["viewport"] = Object{{"scale", "invalid"}, {"marker", marker}};
    const Object clean{readWorkspace(changed, false)};
    check(clean.value("viewport") == Object{{"x", 8}, {"y", 12}, {"scale", .75}, {"marker", marker}});
    const Object persisted{readProject(withWorkspace(project, clean), false)};
    check(workspaceOf(persisted) == clean && viewValue(persisted, "futureView") == view.value("futureView"));
}

static void indexedValidation()
{
    Registry registry;
    registry.add({"ports",
                  "Ports",
                  {{"x", "number", true}, {"y", "number", true}},
                  {{"n", "number"}, {"label", "text"}},
                  {plainMethod("native", [](const Invocation&) { return QJsonValue{}; })}});

    const auto node = [](const QString& id) {
        return Object{{"id", id}, {"stepType", ref("ports")}, {"algorithm", ref("native")}, {"params", Object{}}};
    };
    const auto wire = [](const QString& from, const QString& output, const QString& to, const QString& input) {
        return Object{{"from", endpoint(from, output)}, {"to", endpoint(to, input)}};
    };
    Object graph{
        {"schemaVersion", 2},
        {"id", "indexed"},
        {"nodes", Array{node("a"), node("b"), node("c"), node("tail"), node("end"), node("solo"), node("d")}},
        {"edges", Array{wire("a", "n", "b", "x"), wire("b", "label", "c", "x"), wire("c", "n", "a", "x"),
                        wire("tail", "n", "b", "x"), wire("a", "n", "end", "x"), wire("end", "label", "end", "y"),
                        wire("solo", "n", "solo", "x"), wire("a", "n", "ghost", "x"), wire("ghost", "n", "d", "x"),
                        wire("d", "n", "a", "y")}}};
    // Incompatible edges and endpoints with no node still count toward reachability. A compatible
    // edge gets its cycle message in saved order, and duplicates are reported before the wire itself.
    check(validate(graph, registry) == QStringList{"This connection would form a cycle through a.",
                                                   "b.label is incompatible with c.x. Choose matching port types.",
                                                   "This connection would form a cycle through c.",
                                                   "Multiple connections into b/x",
                                                   "end.label is incompatible with end.y. Choose matching port types.",
                                                   "This connection would form a cycle through solo.",
                                                   "a.n is incompatible with ghost.x. Choose matching port types.",
                                                   "ghost.n is incompatible with d.x. Choose matching port types.",
                                                   "This connection would form a cycle through d."});

    graph["edges"] = Array{wire("tail", "n", "b", "x")};
    const Object from{endpoint("a", "n")};
    const Object to{endpoint("b", "x")};
    check(wireIssue(graph, registry, from, to).isEmpty());
    graph["edges"] = Array{Object{{"from", endpoint("b", "n")}, {"to", Object{{"node", 42}, {"port", "x"}}}},
                           wire("", "n", "a", "x")};
    check(wireIssue(graph, registry, from, to) == "This connection would form a cycle through a.");
    check(validate(graph, registry) == QStringList{"Invalid connection endpoint."});

    Object body{{"schemaVersion", 2},
                {"id", "body"},
                {"nodes", Array{node("left"), node("right")}},
                {"edges", Array{wire("left", "n", "right", "x"), wire("right", "n", "left", "x")}}};
    const Object component{{"componentVersion", 1},
                           {"id", "loop"},
                           {"version", 1},
                           {"title", "Loop"},
                           {"graph", body},
                           {"inputs", Array{Object{{"id", "in"}, {"node", "right"}, {"port", "y"}}}},
                           {"outputs", Array{Object{{"id", "out"}, {"node", "left"}, {"port", "n"}}}}};
    graph["nodes"] = Array{instanceNode(component, "tool"), node("tail")};
    graph["edges"] = Array{wire("tool", "out", "tail", "x"), wire("tail", "n", "tool", "in")};
    check(validate(graph, registry) == QStringList{"This connection would form a cycle through tool.",
                                                   "This connection would form a cycle through tail.",
                                                   "tool / This connection would form a cycle through left.",
                                                   "tool / This connection would form a cycle through right."});
}

static void validationDiagnosticOrder()
{
    Registry registry;
    const auto run = [](const Invocation&) { return QJsonValue{}; };
    const Method native{"native", "Native", {{"gain", "Gain", Number{1, 0, 2}}, {"label", "Label", Text{}}}, run};
    registry.add(
        {"pipe", "Pipe", {{"a", "number"}, {"z", "number"}}, {{"n", "number"}}, {native, plainMethod("disabled", {})}});
    registry.add({"variant", "Variant", {}, {}, {plainMethod("native", run)}});

    const auto node = [](const QString& id, const QString& stepType, const QString& method = "native",
                         const Object& params = {}) {
        return Object{{"id", id}, {"stepType", ref(stepType)}, {"algorithm", ref(method)}, {"params", params}};
    };
    const auto wire = [](const QString& from, const QString& output, const QString& to, const QString& input) {
        return Object{{"from", endpoint(from, output)}, {"to", endpoint(to, input)}};
    };
    Object graph{
        {"schemaVersion", 2},
        {"id", "diagnostics"},
        {"nodes", Array{node("bad", "retired"), node("twice", "pipe", "native", {{"gain", -1}, {"label", 7}}),
                        node("twice", "variant"), node("off", "pipe", "disabled"), node("method", "pipe", "absent")}},
        {"edges",
         Array{wire("twice", "n", "off", "a"), wire("off", "invalid", "twice", "a"), wire("bad", "n", "twice", "a")}}};
    check(validate(graph, registry) ==
          QStringList{"method: missing algorithm absent@1", "off: missing algorithm disabled@1",
                      "bad: missing step type retired@1", "This connection would form a cycle through twice.",
                      "off.invalid is incompatible with twice.a. Choose matching port types.",
                      "Multiple connections into twice/a",
                      "bad.n is incompatible with twice.a. Choose matching port types.", "twice: connect input z.",
                      "twice: invalid gain.", "twice: invalid label.", "Duplicate node ID twice"});

    const Object body{{"schemaVersion", 2},
                      {"id", "body"},
                      {"nodes", Array{node("available", "pipe"), node("lost", "retired")}},
                      {"edges", Array{}}};
    const Object component{{"componentVersion", 1},
                           {"id", "module"},
                           {"version", 1},
                           {"title", "Module"},
                           {"graph", body},
                           {"inputs", Array{Object{{"id", "in"}, {"node", "available"}, {"port", "missing"}},
                                            Object{{"id", "offline"}, {"node", "lost"}, {"port", "x"}}}},
                           {"outputs", Array{Object{{"id", "out"}, {"node", "available"}, {"port", "missing"}}}},
                           {"controls", Array{Object{{"id", "alias"}, {"node", "available"}, {"param", "gain"}},
                                              Object{{"id", "ghost"}, {"node", "available"}, {"param", "missing"}},
                                              Object{{"id", "offline"}, {"node", "lost"}, {"param", "gain"}}}}};
    Object instance{instanceNode(component, "tool", {{"alias", 3}})};
    graph["nodes"] = Array{instance};
    graph["edges"] = Array{};
    const QStringList bodyIssues{"tool / lost: missing step type retired@1", "tool / available: connect input a.",
                                 "tool / available: connect input z.", "tool / available: invalid gain."};
    const QStringList instanceIssues{"tool: component inputs in refers to missing available.missing.",
                                     "tool: component outputs out refers to missing available.missing.",
                                     "tool: component controls ghost refers to missing available.missing.",
                                     "tool: connect input in.",
                                     "tool: connect input offline.",
                                     "tool: invalid alias."};
    check(validate(graph, registry) == instanceIssues + bodyIssues);

    instance["stepType"] = ref("smartflow.component", 2);
    instance["algorithm"] = ref("other-module");
    graph["nodes"] = Array{instance};
    check(validate(graph, registry) == QStringList{"tool: missing step type smartflow.component@2"} + bodyIssues);
}

static void statefulModels()
{
    Object graph{readFile(QString(FIXTURES) + "/../../examples/number.graph.json")};
    graph["futureGraphKey"] = "preserved";
    WorkspaceData savedWorkspace{graph};
    check(savedWorkspace.graph() == graph && savedWorkspace.workspace() == readWorkspace(graph));
    check(!savedWorkspace.issues(Registry{}).isEmpty()); // unavailable registrations remain loadable
    Object beforeWorkspace{savedWorkspace.workspace()};
    Object unsupportedGraph{graph};
    unsupportedGraph["schemaVersion"] = 1;
    check(structureIssue(unsupportedGraph) == "Unsupported graph schema version. Expected version 2.");
    check(throws([&] { savedWorkspace.replace(unsupportedGraph); }));
    check(throws(
        [&] {
            readProject(Object{{"id", "unsupported"}, {"projectVersion", 1}, {"graphs", Array{unsupportedGraph}}});
        }));
    Object brokenGraph{graph};
    brokenGraph["edges"] = Array{Object{{"from", endpoint("source", "number")}, {"to", 1}}};
    check(throws([&] { savedWorkspace.replace(brokenGraph); }));
    check(savedWorkspace.workspace() == beforeWorkspace);

    Object definition{readFile(QString(FIXTURES) + "/../../examples/scale-twice.component.json")};
    definition["futureComponentKey"] = "preserved";
    Component component{definition};
    check(component.issue().isEmpty() && component.definition() == definition);
    check(component.instance("tool", {{"first-factor", 4}}) == instanceNode(definition, "tool", {{"first-factor", 4}}));
    Component unavailable{Object{{"future", "preserved"}}};
    check(!unavailable.issue().isEmpty() && unavailable.definition()["future"] == "preserved");
    unavailable.replace(definition);
    check(unavailable.issue().isEmpty() && unavailable.definition() == definition);
    unavailable.replace(Object{{"future", "preserved"}});

    Object input{{"projectVersion", 1},
                 {"id", "project"},
                 {"graphs", Array{graph}},
                 {"components", Array{}},
                 {"futureProjectKey", "preserved"},
                 {"workspace", Object{{"active", graph["id"]},
                                      {"futureWorkspaceKey", "preserved"},
                                      {"graphs", Object{{graph["id"].toString(), Object{{"futureViewKey", 42}}}}}}}};
    Project project{input};
    check(project.data()["futureProjectKey"] == "preserved" && project.workspaceData().graph() == graph);
    Object beforeProject{project.data()};
    check(throws([&] { project.setActiveGraph("missing"); }));
    check(throws([&] { project.addComponent(unavailable); }));
    check(throws([&] { project.replace(Object{{"projectVersion", 3}}); }));
    check(throws([&] { project.replace(brokenGraph); }));
    check(project.data() == beforeProject);
    project.addComponent(component);
    check(project.data()["components"].toArray().contains(definition));
    project.removeComponent(definition["id"].toString(), definition["version"].toInt());
    check(project.data()["components"].toArray().isEmpty());
    Object secondGraph{graph};
    secondGraph["id"] = "second";
    project.addGraph(secondGraph);
    check(project.activeGraph() == "second" && project.workspaceData().graph() == secondGraph);
    check(project.workspaceData(graph["id"].toString()).workspace() ==
          workspaceOf(project.data(), graph["id"].toString()));
    check(throws([&] { project.workspaceData("missing"); }));
    project.setActiveGraph(graph["id"].toString());
    Object beforeCollision{project.data()};
    check(throws([&] { project.setWorkspaceData(WorkspaceData{secondGraph}); }));
    check(project.data() == beforeCollision);
    project.setWorkspaceData(savedWorkspace);
    check(project.workspaceData().graph()["futureGraphKey"] == "preserved");
    check(project.data()["workspace"].toObject()["futureWorkspaceKey"] == "preserved");
    check(project.data()["workspace"]
              .toObject()["graphs"]
              .toObject()[graph["id"].toString()]
              .toObject()["futureViewKey"] == 42);
    project.removeGraph("second");
    check(project.graphIds().size() == 1 && project.data()["futureProjectKey"] == "preserved");
}

static void projectRemovesExactComponentVersion()
{
    const Object sample{readProject(readFile(QString(FIXTURES) + "/../../examples/component.project.json"))};
    const QString id{"scale-twice"};
    constexpr qint64 olderVersion{9'007'199'254'740'992};
    constexpr qint64 newerVersion{olderVersion + 1};
    const Object original{sample.value("components").toArray().first().toObject()};
    Object older{original};
    older["version"] = olderVersion;
    Object newer{older};
    newer["version"] = newerVersion;
    const Object all{withComponent(withComponent(sample, older), newer)};
    const Object decoded{QJsonDocument::fromJson(QJsonDocument{all}.toJson()).object()};
    const Object removed{withoutComponentVersion(decoded, id, newerVersion)};
    check(removed.value("components") == Array{original, older} && removed.value("graphs") == sample.value("graphs"));
    check(withoutComponentVersion(decoded, id, newerVersion + 1) == decoded);
    check(throws([&] { withoutComponent(decoded, id, 1); }));

    Project model{decoded};
    model.removeComponentVersion(id, olderVersion);
    check(model.data().value("components") == Array{original, newer});
    check(throws([&] { model.removeComponent(id, 1); }));
    const Object plain{readFile(QString(FIXTURES) + "/../../examples/number.graph.json")};
    model.setWorkspaceData(WorkspaceData{plain});
    model.removeComponent(id, 1);
    model.removeComponentVersion(id, olderVersion);
    check(model.data().value("components") == Array{newer});
}

static void projectComponentStorage()
{
    const Object embedded{readFile(QString(FIXTURES) + "/component-embedded.project.json")};
    const Object sample{readFile(QString(FIXTURES) + "/../../examples/component.project.json")};
    const Object project{readProject(sample)};
    check(embedded["projectVersion"] == 1 && sample["projectVersion"] == projectFileVersion);
    check(readProject(embedded) == project && readProject(projectForFile(project)) == project);

    const Object graph{workspaceOf(project)["graph"].toObject()};
    const Object tool{findNode(graph, "tool")};
    const Object definition{componentOf(tool)};
    Object reference{tool};
    reference.remove("component");
    check(!definition.isEmpty() && componentSteps(tool).size() == 2 && componentOutputs(tool).size() == 1);
    check(findNode(sample["graphs"].toArray().at(0).toObject(), "tool") == reference);
    check(workspaceOf(sample)["graph"] == graph);
    const Object portable{graphForFile(graph)};
    check(portable["components"] == Array{definition} && findNode(portable, "tool") == reference);
    check(graphFromFile(portable) == graph && readWorkspace(portable)["graph"] == graph);

    Object future{definition};
    future["componentVersion"] = 99;
    future["unknown"] = Object{{"kept", true}};
    Object unavailable{portable};
    unavailable["components"] = Array{future};
    const Object missing{readProject(unavailable)};
    const Object missingGraph{workspaceOf(missing)["graph"].toObject()};
    check(componentOf(findNode(missingGraph, "tool")).isEmpty());
    check(validate(missingGraph, Registry{}).contains("tool: missing component scale-twice@1"));
    check(graphForFile(missingGraph).value("components").toArray() == Array{future});
    const Object missingFile{projectForFile(missing)};
    check(missingFile["components"] == Array{future} &&
          !missingFile["graphs"].toArray().at(0).toObject().contains("components"));
    check(graphForFile(workspaceOf(missingFile)["graph"].toObject()).value("components").toArray() == Array{future});
    const Object repaired{withComponent(missing, definition)};
    check(repaired["components"] == Array{future, definition});
    check(componentOf(findNode(workspaceOf(repaired)["graph"].toObject(), "tool")) == definition);
    check(readProject(projectForFile(repaired)) == repaired);

    Object conflicting{definition};
    conflicting["title"] = "Incoming scale";
    Object newer{conflicting};
    newer["version"] = 2;
    Object incoming{portable};
    incoming["id"] = "incoming";
    incoming["components"] = Array{conflicting, newer};
    Object later{reference};
    later["id"] = "later";
    later["algorithm"] = ref("scale-twice", 2);
    incoming["nodes"] = Array{findNode(graph, "source"), reference, later};
    const Object imported{withGraph(project, incoming)};
    const Object reopenedGraph{workspaceOf(imported)["graph"].toObject()};
    check(imported["components"].toArray().size() == 3 &&
          graphsUsingComponent(imported, "scale-twice", 1) == QStringList{"component-demo"});
    check(graphsUsingComponent(imported, "scale-twice", 2).isEmpty());
    check(graphsUsingComponent(imported, "scale-twice-2", 1) == QStringList{"incoming"} &&
          graphsUsingComponent(imported, "scale-twice-2", 2) == QStringList{"incoming"});
    check(componentOf(findNode(reopenedGraph, "tool"))["title"] == "Incoming scale");
    check(withoutComponentVersion(withoutGraph(imported, "incoming"), "scale-twice-2", 2)["components"]
              .toArray()
              .size() == 2);
    incoming["id"] = "another-import";
    const Object repeated{withGraph(imported, incoming)};
    check(repeated["components"] == imported["components"]);
    check(graphsUsingComponent(repeated, "scale-twice-2", 1) == QStringList{"incoming", "another-import"});

    Object old{definition};
    auto oldBody{old["graph"].toObject()};
    oldBody["schemaVersion"] = 1;
    old["graph"] = oldBody;
    Object oldProject{sample};
    oldProject["components"] = Array{old};
    check(throws([&] { readProject(oldProject); }));
    Object oldGraph{portable};
    oldGraph["components"] = Array{old};
    check(throws([&] { readWorkspace(oldGraph); }));

    // The project retains opaque definitions from newer versions.
    Object unsupported{definition};
    auto unsupportedBody{unsupported["graph"].toObject()};
    unsupportedBody["schemaVersion"] = 3;
    unsupported["graph"] = unsupportedBody;
    Object unsupportedProject{sample};
    unsupportedProject["components"] = Array{unsupported};
    const Object opened{readProject(unsupportedProject)};
    check(opened["components"] == Array{unsupported});
    check(validate(workspaceOf(opened)["graph"].toObject(), Registry{})
              .contains("tool: missing component scale-twice@1"));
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

static void projectFileSize()
{
    constexpr qsizetype limit{16 * 1024 * 1024};
    QTemporaryDir directory;
    check(directory.isValid());
    const QString path{directory.filePath("project.json")};
    const auto fileBytes{[&]
                         {
                             QFile file{path};
                             check(file.open(QIODevice::ReadOnly));
                             return file.readAll();
                         }};
    Object project{readProject(readFile(QString(FIXTURES) + "/../../examples/number.graph.json"))};
    project["futureProjectKey"] = "";
    const qsizetype overhead{QJsonDocument(project).toJson(QJsonDocument::Compact).size()};

    writeFile(path, project);
    check(fileBytes() == QJsonDocument(project).toJson() && readProject(readFile(path)) == project);

    const qsizetype nearLimit{limit - 128};
    project["futureProjectKey"] = QString(nearLimit - overhead, QChar('x'));
    check(QJsonDocument(project).toJson(QJsonDocument::Compact).size() == nearLimit);
    check(QJsonDocument(project).toJson().size() > limit);
    writeFile(path, project);
    check(fileBytes().size() == nearLimit);
    check(readProject(readFile(path)) == project);

    // U+00E9 occupies two UTF-8 bytes but only one UTF-16 code unit.
    QString metadata(limit - overhead - 2, QChar('x'));
    metadata.append(QChar(0x00e9));
    project["futureProjectKey"] = metadata;
    check(QJsonDocument(project).toJson(QJsonDocument::Compact).size() == limit);
    writeFile(path, project);
    const QByteArray saved{fileBytes()};
    check(saved.size() == limit && readProject(readFile(path)) == project);

    const Object lastSaved{project};
    metadata.append(QChar('x'));
    project["futureProjectKey"] = metadata;
    check(QJsonDocument(project).toJson(QJsonDocument::Compact).size() == limit + 1);
    check(throws([&] { writeFile(path, project); }));
    check(fileBytes() == saved && readProject(readFile(path)) == lastSaved);
}

static void unreadableJsonFiles()
{
    QTemporaryDir directory;
    check(directory.isValid());
    const QString path{directory.filePath("input.json")};
    const auto issueOf = [&](const QByteArray& bytes)
    {
        QFile file{path};
        check(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size());
        file.close();
        try
        {
            readFile(path);
        }
        catch (const std::exception& error)
        {
            return QString::fromUtf8(error.what());
        }
        return QString{};
    };
    check(issueOf("{}").isEmpty());
    QJsonParseError error;
    QJsonDocument::fromJson("{\"id\":", &error);
    check(issueOf("{\"id\":") == "Unreadable JSON file: " + error.errorString());
    check(issueOf("[]") ==
          "Unreadable JSON file: expected an object ({...}) at the top level, not a list or a single value.");
}

static void projects()
{
    // Version-1 workspaces and graphs open as one-graph projects and come back unchanged.
    for (auto name : {"reference-default.json", "reference-edited.json"})
    {
        Object w{readFile(QString(FIXTURES) + "/" + name)};
        const auto graph{w["graph"].toObject()};
        const detail::GraphView snapshot{graph};
        const auto nodes = graph["nodes"].toArray();
        const auto edges = graph["edges"].toArray();
        check(snapshot.structureIssue().isEmpty());
        check(snapshot.nodes().size() == nodes.size() && snapshot.edges().size() == edges.size());
        for (qsizetype i{0}; i < nodes.size(); ++i)
        {
            const detail::NodeView& node{snapshot.nodes().at(i)};
            check(node.json() == nodes.at(i).toObject() && snapshot.findNode(node.id()) == &node);
        }
        for (qsizetype i{0}; i < edges.size(); ++i)
        {
            const detail::GraphEdge& edge{snapshot.edges().at(i)};
            const auto saved{edges.at(i).toObject()};
            check(endpoint(edge.from.node.value, edge.from.port) == saved["from"].toObject());
            check(endpoint(edge.to.node.value, edge.to.port) == saved["to"].toObject());
        }
        Object p{readProject(w)};
        check(projectIssue(p).isEmpty() && graphIds(p).size() == 1);
        check(workspaceOf(p) == readWorkspace(w) && readProject(p) == p);
        check(readProject(snapshot.json())["graphs"].toArray().first() == w["graph"]);
    }
    auto node{[](QString id) {
        return Object{{"id", id}, {"stepType", ref("count")}, {"algorithm", ref("add")}, {"params", Object{}}};
    }};
    auto graph{[&](QString id, Array nodes) {
        return Object{{"schemaVersion", 2}, {"id", id}, {"nodes", nodes}, {"edges", Array{}}};
    }};
    Object noted{node("a")};
    noted["future"] = "kept";
    Object first{graph("first", {noted, node("b")})};
    Object second{graph("second", {node("c")})};
    first["future"] = "kept";
    Object project{
        {"projectVersion", 1},
        {"id", "pair"},
        {"graphs", Array{first, second}},
        {"components", Array{Object{{"id", "kept"}}}},
        {"future", "kept"},
        {"workspace",
         Object{{"active", "second"},
                {"future", 1},
                {"graphs", Object{{"first", Object{{"positions", Object{{"a", Object{{"x", 90000}, {"y", 5}}}}},
                                                   {"selection", "b"},
                                                   {"viewers", Object{{"table", 3}}}}}}}}}};
    Object p{readProject(project)};
    check(activeGraph(p) == "second" && graphIds(p) == QStringList({"first", "second"}));
    check(p["future"] == "kept" && p["components"] == project["components"]);
    check(p["workspace"].toObject()["future"] == 1);
    Object view{workspaceOf(p, "first")};
    check(view["graph"] == first && view["selection"] == "b");
    check(p["graphs"].toArray().first() == first);                     // unknown graph and node keys included
    check(view["positions"].toObject()["a"].toObject()["x"] == 10000); // imported coordinates are bounded
    check(workspaceOf(p)["graph"] == second && throws([&] { workspaceOf(p, "missing"); }));
    check(workspaceOf(p)["selection"] == "c"); // no stored view: selected like a bare graph
    check(workspaceOf(withActiveGraph(p, "first")) == view && throws([&] { withActiveGraph(p, "missing"); }));
    // Editing the active graph keeps the other graph and every unknown key.
    Object edited{workspaceOf(p)};
    edited["graph"] = graph("second", {node("c"), node("d")});
    edited["column"] = 40;
    Object next{withWorkspace(p, edited)};
    check(workspaceOf(next) == readWorkspace(edited, false) && workspaceOf(next, "first") != view);
    check(workspaceOf(next, "first")["graph"] == first && workspaceOf(next, "first")["column"] == 40);
    auto firstView{next["workspace"].toObject()["graphs"].toObject()["first"].toObject()};
    check(firstView["viewers"] == Object{{"table", 3}} && next["future"] == "kept");
    // Replacing the active graph renames its slot; another graph's ID is refused.
    edited["graph"] = graph("third", {node("e")});
    Object renamed{withWorkspace(p, readWorkspace(edited, false))};
    check(graphIds(renamed) == QStringList({"first", "third"}) && activeGraph(renamed) == "third");
    check(!renamed["workspace"].toObject()["graphs"].toObject().contains("second"));
    // The slot keeps its unknown view keys through a change of ID and back.
    Object swapped{workspaceOf(withActiveGraph(p, "first"))};
    swapped["graph"] = graph("fourth", {node("e")});
    Object away{withWorkspace(withActiveGraph(p, "first"), readWorkspace(swapped, false))};
    auto views{away["workspace"].toObject()["graphs"].toObject()};
    check(!views.contains("first") && views["fourth"].toObject()["viewers"] == Object{{"table", 3}});
    Object back{withWorkspace(away, view)};
    check(workspaceOf(back) == view);
    check(back["workspace"].toObject()["graphs"].toObject()["first"].toObject()["viewers"] == Object{{"table", 3}});
    edited["graph"] = graph("first", {node("e")});
    check(throws([&] { withWorkspace(p, readWorkspace(edited, false)); }));
    // Structural errors are refused before anything is read.
    Object broken{project};
    broken["graphs"] = Array{first, first};
    check(projectIssue(broken).contains("Duplicate") && throws([&] { readProject(broken); }));
    broken["graphs"] = Array{};
    check(!projectIssue(broken).isEmpty());
    broken = project;
    broken["workspace"] = Object{{"graphs", Object{{"first", 1}}}};
    check(!projectIssue(broken).isEmpty() && throws([&] { readProject(broken); }));
    broken = project;
    broken["projectVersion"] = 3;
    check(throws([&] { readProject(broken); }));
}

static Object status(const Object& run, QString node)
{
    return run["nodes"].toObject()[node].toObject();
}

static Object stableReport(Object run)
{
    run.remove("id");
    run.remove("elapsedMs");
    auto nodes{run.value("nodes").toObject()};
    for (const QString& id : nodes.keys())
    {
        auto entry{nodes.value(id).toObject()};
        for (const char* timing : {"readyMs", "startedMs", "finishedMs"})
            entry.remove(timing);
        nodes[id] = entry;
    }
    run["nodes"] = nodes;
    return run;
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
    reject({"second: missing algorithm retired@1"});
    // A malformed host registration for an empty reference cannot supply ports for a missing node.
    registry.add({{}, {}, {{"x", "checked"}}, {}, {plainMethod("native", invoke)}, 0});
    graph["nodes"] = Array{node};
    graph["edges"] = Array{Object{{"from", endpoint("first", "value")}, {"to", endpoint("missing", "x")}}};
    reject({"first.value is incompatible with missing.x. Choose matching port types."});
    check(!wireIssue(graph, registry, endpoint("first", "value"), endpoint("missing", "x")).isEmpty());
}

static void planLifetime()
{
    const Object source{{"id", "source"}, {"stepType", ref("item")}, {"algorithm", ref("produce")}, {"params", Object{}}};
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
    const Object source{{"id", "source"}, {"stepType", ref("source")}, {"algorithm", ref("read")}, {"params", Object{}}};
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
          missingMethod["diagnostics"].toArray().contains("other: missing algorithm produce@2147483649"));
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

static void scheduling()
{
    using namespace std::chrono;
    const ExecutionOptions parallel4{ExecutionOptions::Parallel, 4};
    std::atomic_bool stop{false};
    std::atomic_int active{0};
    std::atomic_int peak{0};
    std::atomic_int wanted{1};
    std::atomic_int threads{0};
    std::mutex mutex;
    QStringList order;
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
    const QList<Port> numberIn{{"x", "number"}};
    const QList<Port> numberOut{{"n", "number"}};
    // Most steps here have one reentrant method, called free.
    const auto freeStep = [](QString id, QList<Port> inputs, QList<Port> outputs, Operation run, Operation preview = {})
    {
        return Step{id, id, inputs, outputs, {reentrantMethod("free", run, preview)}};
    };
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

    // One failure skips its consumers; the other branch still finishes.
    r.add(freeStep("flaky", {}, numberOut,
                   [&](const Invocation& c) -> QJsonValue
                   {
                       if (c.params["fail"].toBool())
                           throw std::runtime_error("boom");
                       return c.params["value"].toInt(1);
                   }));
    r.add(freeStep("next", numberIn, numberOut,
                   [&](const Invocation& c)
                   {
                       std::lock_guard<std::mutex> lock{mutex};
                       order << QString::number(c.inputs["x"].toInt());
                       return c.inputs["x"].toInt() + 1;
                   }));
    auto node{[](QString id, QString stepType, Object params = {}) {
        return Object{{"id", id}, {"stepType", ref(stepType)}, {"algorithm", ref("free")}, {"params", params}};
    }};
    auto wire{[](QString from, QString to, QString output = "n", QString input = "x") {
        return Object{{"from", endpoint(from, output)}, {"to", endpoint(to, input)}};
    }};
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
    // Anything an operation throws fails its own step only.
    const Execution device{true, 1, {"device"}};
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
    // Sequential runs take the first ready step in file order, as before.
    Object chain{branches};
    chain["nodes"] = Array{node("c", "next"), node("a", "flaky", {{"value", 10}}), node("b", "next"), node("e", "next"),
                           node("d", "flaky", {{"value", 20}})};
    chain["edges"] = Array{wire("a", "c"), wire("d", "b"), wire("b", "e")};
    order.clear();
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
    Object alone{{"schemaVersion", 2}, {"id", "alone"}, {"nodes", Array{node("one", "single")}}, {"edges", Array{}}};
    Cache shared;
    check(execute(alone, r, {}, stop, {}, &shared)["outputs"] == Object{{"one", 7}});
    Object again{execute(alone, changed, {}, stop, {}, &shared)};
    check(status(again, "one")["status"] == "complete" && again["values"].toObject()["one"].toObject()["more"] == 2);
    // Several outputs need an object keyed by port.
    Object raw{alone};
    raw["nodes"] = Array{node("one", "single", {{"raw", true}})};
    check(status(execute(raw, changed, {}, stop), "one")["reason"] == "Missing output only.");

    // A cached result with the right port but an invalid numeric value must also be computed again.
    Registry numeric;
    numeric.addOutputValidator("number@1", [](const QJsonValue&) { return QString{}; });
    numeric.add(freeStep("single", {}, {{"only", "number@1"}}, [](const Invocation&) { return 7; }));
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

    // Progress moves forward only and ends at 1; a step waiting for a thread is ready.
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
    // Progress and values published from an operation's own thread are safe in both modes.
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

    // Previews reach waiting steps in Parallel mode too, but never beside a step their policy excludes.
    std::atomic_int guardedActive{0};
    std::atomic_bool overlapped{false};
    std::atomic_bool viewed{false};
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

    // Both an explicit retraction and an exception clear the entire chain of derived previews.
    // The final operation reads only the settled port, even after a later valid preview.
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

    // Cancelling a parallel run lets running steps stop cooperatively and starts nothing else.
    std::atomic_int began{0};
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
    using namespace std::chrono;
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
    const Object first{{"id", "first"}, {"stepType", ref("worker")}, {"algorithm", ref("parallel")}, {"params", Object{}}};
    Object second{first};
    second["id"] = "second";
    const Object graph{{"schemaVersion", 2}, {"id", "shutdown"}, {"nodes", Array{first, second}}, {"edges", Array{}}};
    const ExecutionPlan plan{graph, registry};
    const ExecutionOptions options{ExecutionOptions::Parallel, 2};
    const std::atomic_bool stop{false};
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

static void components()
{
    Registry r;
    std::atomic_int sums{0};
    const QList<Port> numberOut{{"out", "number"}};
    const Method constant{"const", "Constant", {{"value", "Value", Number{1, -100, 100}}}, [](const Invocation& c) {
                              return c.params["value"];
                          }};
    r.add({"num", "Number", {}, {{"n", "number"}}, {constant}});
    auto sumInputs{[](const Invocation& c) -> QJsonValue
                   { return c.inputs["a"].toDouble() + c.inputs["b"].toDouble() + c.params["extra"].toDouble(); }};
    auto countedSum{[&](const Invocation& c) -> QJsonValue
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
    check(throws(
        []
        {
            Registry reserved;
            reserved.add({"smartflow.component"});
        }));

    auto node{[](QString id, QString stepType, QString method, Object params = {}) {
        return Object{{"id", id}, {"stepType", ref(stepType)}, {"algorithm", ref(method)}, {"params", params}};
    }};
    auto wire{[](QString from, QString out, QString to, QString in) {
        return Object{{"from", endpoint(from, out)}, {"to", endpoint(to, in)}};
    }};
    auto withParams{[](Object g, QString id, Object params)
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
                    }};
    auto sink{[](const Object& run) { return run["outputs"].toObject().value("sink"); }};
    const Object graph{
        {"schemaVersion", 2},
        {"id", "g"},
        {"nodes", Array{node("src", "num", "const", {{"value", 3}}), node("a1", "add", "sum", {{"extra", 1}}),
                        node("p", "pair", "calc"), node("sink", "add", "sum")}},
        {"edges", Array{wire("src", "n", "a1", "a"), wire("a1", "out", "p", "x"), wire("p", "double", "sink", "a"),
                        wire("p", "half", "sink", "b")}}};
    std::atomic_bool stop{false};
    const Object plain{execute(graph, r, {}, stop)};
    check(plain["phase"] == "complete" && sink(plain) == 10 && plain["scopes"].toObject().isEmpty());

    // The chosen steps offer their open inputs, their outputs and their parameters.
    const Object rows{componentCandidates(graph, r, {"a1", "p"})};
    auto row{[&](QString section, QString id)
             {
                 for (auto v : rows[section].toArray())
                     if (v.toObject()["id"] == id)
                         return v.toObject();
                 return Object{};
             }};
    check(rows["inputs"].toArray().size() == 2 && rows["outputs"].toArray().size() == 3 &&
          rows["controls"].toArray().size() == 1);
    check(row("inputs", "a").value("required") == true && row("inputs", "b").value("required") == false);
    check(row("inputs", "a").value("node") == "a1" && row("inputs", "a").value("schema") == "number");
    check(row("outputs", "double").value("required") == true && row("outputs", "half").value("exposed") == true);
    check(row("outputs", "out").value("exposed") == false && row("controls", "extra").value("exposed") == false);
    Object choice{rows};
    Object control{row("controls", "extra")};
    control["exposed"] = true;
    choice["controls"] = Array{control};
    const Object tool{makeComponent(graph, r, {"a1", "p"}, "scale-pair", " Scale pair ", choice)};
    const Component model{Component::fromGraph(graph, r, {"a1", "p"}, "scale-pair", " Scale pair ", choice)};
    check(model.definition() == tool);
    check(componentIssue(tool).isEmpty() && tool["title"] == "Scale pair" && tool["version"] == 1);
    check(tool["inputs"].toArray().size() == 2 && tool["outputs"].toArray().size() == 2 &&
          tool["controls"].toArray().size() == 1);
    check(tool["graph"].toObject()["nodes"].toArray().size() == 2 &&
          tool["graph"].toObject()["edges"].toArray().size() == 1);

    // One instance replaces the steps, keeps the wiring and runs to the same result.
    const Object packed{collapsed(graph, {"a1", "p"}, tool, "tool")};
    check(model.collapse(graph, {"a1", "p"}, "tool") == packed);
    check(packed["nodes"].toArray().size() == 3 && packed["edges"].toArray().size() == 3 &&
          validate(packed, r).isEmpty() && structureIssue(packed).isEmpty());
    const Object instance{findNode(packed, "tool")};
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

    // A control value replaces the parameter saved in the component and is checked like one.
    const Object tuned{withParams(packed, "tool", {{"extra", 5}})};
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
    // Keep component identity and wiring while changing the embedded steps.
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

    // Expanding puts the steps back with the control values applied.
    Object ids;
    const Object opened{expanded(tuned, "tool", &ids)};
    check(ids == Object{{"a1", "a1"}, {"p", "p"}} && opened["nodes"].toArray().size() == 4 &&
          opened["edges"].toArray().size() == 4 && validate(opened, r).isEmpty());
    check(findNode(opened, "a1")["params"] == Object{{"extra", 5}} && sink(execute(opened, r, {}, stop)) == 20);
    check(expanded(packed, "tool")["nodes"].toArray() == graph["nodes"].toArray());
    check(throws([&] { expanded(packed, "sink"); }) && throws([&] { expanded(packed, "missing"); }));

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

    // Steps inside an instance are cached one by one.
    Cache cache;
    sums = 0;
    execute(packed, r, {}, stop, {}, &cache);
    const Object again{execute(packed, r, {}, stop, {}, &cache)};
    check(sums == 2 && status(again, "tool")["status"] == "reused" && sink(again) == 10);
    const Object retuned{execute(tuned, r, {}, stop, {}, &cache)};
    check(sums == 4 && status(retuned, "src")["status"] == "reused" &&
          status(retuned, "tool")["status"] == "complete" && sink(retuned) == 20);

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

    // What does not fit is refused, and the reason names the place.
    auto body{tool["graph"].toObject()};
    auto bodyNodes = body["nodes"].toArray();
    bodyNodes.append(instanceNode(tool, "again"));
    body["nodes"] = bodyNodes;
    Object nested{tool};
    nested["graph"] = body;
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

    // A long instance ID still gives every step an ID of its own.
    const QString longId{QString(79, 'i')};
    const Object lengthy{execute(collapsed(graph, {"a1", "p"}, tool, longId), r, {}, stop)};
    const auto scopes{lengthy["scopes"].toObject()};
    check(sink(lengthy) == 10 && scopes.size() == 2 && scopes.keys()[0].startsWith("c.") &&
          scopes.keys()[0].size() == 42 && scopes.begin().value().toObject()["instance"] == longId &&
          status(lengthy, longId)["status"] == "complete");

    // The project keeps a library of components, several graphs and extra view values per graph.
    const Object project{readProject(packed)};
    const Object stocked{withComponent(project, tool)};
    check(stocked["components"].toArray() == Array{tool} && withComponent(stocked, tool) == stocked &&
          projectIssue(stocked).isEmpty() && readProject(stocked) == stocked);
    Object other{tool};
    other["title"] = "Other";
    check(throws([&] { withComponent(stocked, other); }) && throws([&] { withComponent(stocked, nested); }));
    other["version"] = 2;
    const Object larger{withComponent(stocked, other)};
    check(larger["components"].toArray().size() == 2 && throws([&] { withoutComponent(larger, "scale-pair", 1); }) &&
          withoutComponent(larger, "scale-pair", 2)["components"].toArray() == Array{tool} &&
          withoutComponent(larger, "missing", 1) == larger);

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

int main()
{
    graphTypes();
    instanceSummary();
    flattenedGraphOutput();
    graphViewRoundTrip();
    projectViewCoordinateExtensions();
    indexedValidation();
    validationDiagnosticOrder();
    projectFileSize();
    unreadableJsonFiles();
    statefulModels();
    projectRemovesExactComponentVersion();
    projectComponentStorage();
    stepDeclarations();
    compilePlan();
    planLifetime();
    planCacheIdentity();
    planRunIsolation();
    runContextSnapshot();
    cachedDefaults();
    cachedIdentity();
    cachedResultsStayBounded();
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
    projects();
    scheduling();
    observerAbortsWorkers();
    componentExpansionKeepsConnections();
    componentCollapseRejectsNewCycles();
    components();
}
