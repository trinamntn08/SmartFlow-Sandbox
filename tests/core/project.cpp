#include "support.h"
#include "../../src/flow/graphView.h"
#include <smartflow/component.h>
#include <smartflow/componentStorage.h>
#include <smartflow/graphData.h>
#include <smartflow/project.h>
#include <smartflow/validation.h>
#include <smartflow/workspaceData.h>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
using namespace smartflow;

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

void projectTests()
{
    const Object fixture{readFile(QString(FIXTURES) + "/workspace-normalization.json")};
    check(readWorkspace(fixture.value("input").toObject()) == fixture.value("expected").toObject());
    projectViewCoordinateExtensions();
    statefulModels();
    projectRemovesExactComponentVersion();
    projectComponentStorage();
    projectFileSize();
    unreadableJsonFiles();
    projects();
}
