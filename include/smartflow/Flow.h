#pragma once
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QMap>
#include <QtCore/QStringList>
#include <atomic>
#include <functional>
#include <memory>

namespace smartflow {
using Object = QJsonObject;
using Array = QJsonArray;
struct Invocation {
    Object inputs, params, context;
    std::function<bool()> cancelled;
    std::function<void(QJsonValue)> publish;
};
using Operation = std::function<QJsonValue(const Invocation&)>;
using Observer = std::function<void(const Object&)>;

// A contract has id/version/title, inputs {port:schema}, output {port,schema}.
// An algorithm has id/version/title and parameters {name:{default,label,min,max}}.
struct Implementation {
    Object descriptor;
    Operation invoke;
    Operation preview = {};
};
struct Step {
    Object descriptor;
    QList<Implementation> algorithms;
};
class Registry {
  public:
    void add(Step step);
    const Step* step(Object ref) const;
    const Implementation* algorithm(const Step*, Object ref) const;
    QList<Step> steps() const { return entries.values(); }

  private:
    QMap<QString, Step> entries;
};
Object ref(QString id, int version = 1);
Object endpoint(QString node, QString port);
Object defaults(const Object& algorithm);
Object findNode(const Object& graph, QString id);
Object workspaceFor(Object graph);
Object readWorkspace(Object input, bool imported = true); // throws std::runtime_error on invalid structure
QString structureIssue(const Object& graph);
QString wireIssue(const Object& graph, const Registry&, Object from, Object to);
QStringList validate(const Object& graph, const Registry&);
using Cache = QMap<QByteArray, QJsonValue>;
Object execute(const Object& graph, const Registry&, const Object& context, const std::atomic_bool& stop,
               Observer updates = {}, Cache* cache = nullptr);
Object readFile(const QString& path);
void writeFile(const QString& path, const Object& data);
} // namespace smartflow
