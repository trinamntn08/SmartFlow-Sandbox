#pragma once
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QMap>
#include <QtCore/QStringList>
#include <atomic>
#include <functional>
#include <memory>

namespace smartflow
{
using Object = QJsonObject;
using Array = QJsonArray;

struct Invocation
{
    Object inputs;
    Object params;
    Object context;
    std::function<bool()> cancelled;
    // publish and progress may be called from any thread until the operation returns. In Sequential mode
    // a call from another thread than the invoking one is delivered when the operation returns.
    std::function<void(QJsonValue)> publish;
    std::function<void(double)> progress = [](double) {}; // completed fraction, 0..1
    int threads = 1;                                      // threads this invocation may use itself
};

using Operation = std::function<QJsonValue(const Invocation&)>;
using Observer = std::function<void(const Object&)>;

// A contract has id/version/title, inputs {port:schema} and either output {port,schema} or
// outputs {port:schema}. With output the operation returns the value; with outputs it returns an object
// keyed by port.
// An algorithm has id/version/title, parameters {name:{default,label,min,max}} and an optional
// execution {reentrant:false, threadLimit:1, exclusive:[names]} policy for parallel runs: steps that
// are not reentrant never overlap each other, and steps sharing an exclusive name never overlap. A
// preview function runs on the calling thread under the same policy.
struct Implementation
{
    Object descriptor;
    Operation invoke;
    Operation preview = {};
};

struct Step
{
    Object descriptor;
    QList<Implementation> algorithms;
};

class Registry
{
  public:
    void add(Step step);
    const Step* step(Object ref) const;
    const Implementation* algorithm(const Step*, Object ref) const;

    QList<Step> steps() const
    {
        return entries.values();
    }

  private:
    QMap<QString, Step> entries;
};

// Graph and workspace helpers for building and checking version-1 documents.
Object ref(QString id, int version = 1);
Object endpoint(QString node, QString port);
Object defaults(const Object& algorithm);
Object findNode(const Object& graph, QString id);
Object workspaceFor(Object graph);
Object readWorkspace(Object input, bool imported = true); // throws std::runtime_error on invalid structure
QString structureIssue(const Object& graph);
// A project has projectVersion 1, an id, graphs [version-1 graph], optional components [] and a
// workspace {active, graphs {graphId:{positions,selection,viewport,…}}, panels, column, row}.
// Unknown keys are retained. The active graph is edited through its version-1 workspace view.
QString projectIssue(const Object& project);
Object readProject(Object input, bool imported = true); // project, workspace or graph; throws like readWorkspace
QStringList graphIds(const Object& project);
QString activeGraph(const Object& project);
Object withActiveGraph(Object project, QString graphId);         // throws for an unknown graph
Object workspaceOf(const Object& project, QString graphId = {}); // throws for an unknown graph
// Stores a workspace view in the active graph's slot. Throws when its graph ID belongs to another graph.
Object withWorkspace(Object project, const Object& workspace);
Object outputsOf(const Object& contract); // {port:schema} for either declaration form

// A component packages a small graph behind chosen ports and parameters:
// {componentVersion:1, id, version, title, graph:<version-1 graph without instances>,
//  inputs:[{id,node,port}], outputs:[{id,node,port}], controls:[{id,node,param}]}.
// An instance is a graph node with the contract smartflow.component@1, the component's id and version
// as its algorithm, params {controlId:value} and the definition itself under "component", so a graph
// runs without the library it came from. Its ports are the exposed input and output IDs. A project keeps
// its library in components [].
QString componentIssue(const Object& component);
bool isInstance(const Object& node);
Object instanceNode(const Object& component, QString nodeId, Object params = {});
// Descriptors of any node: the registry's for a step, the exposed interface for an instance. Empty when
// the registration is unavailable or the component is invalid.
Object contractOf(const Registry&, const Object& node);
Object algorithmOf(const Registry&, const Object& node);
// What the chosen nodes could expose: {inputs,outputs:[{id,node,port,schema,required,exposed}],
// controls:[{id,node,param,exposed}]}. A required row is connected to a node outside the choice.
Object componentCandidates(const Object& graph, const Registry&, QStringList nodes);
// Builds a definition from the chosen nodes and the candidate rows to expose (a row with exposed:false
// is left out). Throws when the interface is invalid or leaves a needed input unconnected.
Object makeComponent(const Object& graph, const Registry&, QStringList nodes, QString id, QString title,
                     const Object& choice);
// Replaces the chosen nodes by one instance, or an instance by its steps. Both throw when the graph and
// the component do not fit. ids receives {body node: new node ID}.
Object collapsed(const Object& graph, QStringList nodes, const Object& component, QString instanceId);
Object expanded(const Object& graph, QString instanceId, Object* ids = nullptr);
// The graph as it runs: {graph, scopes {stepId:{instance,node}}, issues []}. A step of an instance has
// the ID instance.node, or c.<hash> when that would be longer than 80 characters.
Object flattened(const Object& graph);
Object withComponent(Object project, const Object& component); // throws when it differs from a stored one
Object withoutComponent(Object project, QString id, int version);
Object withGraph(Object project, const Object& graph); // appended and made active; throws on a used ID
Object withoutGraph(Object project, QString graphId);  // throws for the last graph
// One more value of a graph's saved view, next to positions, selection and viewport. Undefined removes it.
QJsonValue viewValue(const Object& project, QString key, QString graphId = {});
Object withViewValue(Object project, QString key, QJsonValue value, QString graphId = {});

// Validate registered graph wiring before running or accepting an edit.
QString wireIssue(const Object& graph, const Registry&, Object from, Object to);
QStringList validate(const Object& graph, const Registry&);
using Cache = QMap<QByteArray, QJsonValue>;

struct ExecutionOptions
{
    enum Mode
    {
        Sequential,
        Parallel
    } mode = Sequential;

    int maxThreads = 1; // 1..64, shared by every step running at once in Parallel mode
};

// The run has id, graph, phase, nodes {id:{status,readyMs,startedMs,finishedMs,fraction,reason,preview}},
// outputs {id:value of the primary output}, values {id:{port:value}}, completed, total, elapsedMs,
// scopes and diagnostics. An instance runs as its steps: each has its own entry under its step ID (see
// flattened), the instance has a summary entry, and completed and total count steps. Status is waiting, ready, running,
// reused, complete, failed, skipped or cancelled. A failed step skips its consumers and other branches finish; the
// phase is failed once they have. Updates arrive on the calling thread. Sequential mode invokes operations on the
// calling thread, Parallel mode on one scheduler thread per running step.
Object execute(const Object& graph, const Registry&, const Object& context, const std::atomic_bool& stop,
               Observer updates = {}, Cache* cache = nullptr, ExecutionOptions options = {});
// JSON file I/O uses the same document representation as the in-memory helpers.
Object readFile(const QString& path);
void writeFile(const QString& path, const Object& data);
} // namespace smartflow
