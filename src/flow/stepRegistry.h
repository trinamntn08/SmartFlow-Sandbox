#pragma once
#include <smartflow/types.h>
#include <QtCore/QList>
#include <QtCore/QMap>
#include <QtCore/QString>
#include <functional>

namespace smartflow
{
struct Invocation
{
    Object inputs;
    Object params;
    Object context;
    std::function<bool()> cancelled;
    // publish and progress may be called from any thread until the operation returns. In Sequential mode
    // a call from another thread than the invoking one is delivered when the operation returns.
    std::function<void(QJsonValue)> publish;
    std::function<void(double)> progress{[](double) {}}; // completed fraction, 0..1
    int threads{1};                                      // threads this invocation may use itself
};

using Operation = std::function<QJsonValue(const Invocation&)>;
// Return an empty string to accept a settled value, or a diagnostic to reject it.
using OutputValidator = std::function<QString(const QJsonValue&)>;

// A step type has id/version/title, inputs {port:schema} and either output {port,schema} or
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
    Operation preview{};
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

    QList<Step> steps() const;

    void addOutputValidator(QString schema, OutputValidator validator);
    bool hasOutputValidator(const QString& schema) const;
    QString outputIssue(const QString& schema, const QJsonValue& value) const;

  private:
    friend class ExecutionPlan;
    QMap<QString, Step> entries;
    QMap<QString, OutputValidator> outputValidators;
};

// Build an ID/version reference for a step type or algorithm.
Object ref(QString id, int version = 1);
Object defaults(const Object& algorithm);
Object outputsOf(const Object& stepType); // {port:schema} for either declaration form
} // namespace smartflow
