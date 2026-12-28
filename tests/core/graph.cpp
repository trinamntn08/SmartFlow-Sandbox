#include "support.h"
#include "../../src/flow/graphView.h"
#include <smartflow/component.h>
#include <smartflow/componentStorage.h>
#include <smartflow/graphData.h>
#include <smartflow/project.h>
#include <smartflow/validation.h>
#include <QTemporaryDir>
#include <algorithm>
using namespace smartflow;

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

    malformed = graph;
    malformed["id"] = QString(80, 'i');
    check(structureIssue(malformed).isEmpty());
    malformed["id"] = QString(81, 'i');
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
          QStringList{"method: missing method absent@1", "off: missing method disabled@1",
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

void graphTests()
{
    graphTypes();
    graphViewRoundTrip();
    indexedValidation();
    validationDiagnosticOrder();
}
