#pragma once
#include <smartflow/types.h>
#include <QtCore/QList>
#include <QtCore/QMap>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <functional>
#include <optional>
#include <variant>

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

/// @brief A named input or output of a step. Connected ports carry the same type, such as "number@1".
struct Port
{
    QString name;
    QString type;
    bool optional{false}; // an input that may stay unconnected
};

struct Number
{
    double defaultValue{0};
    std::optional<double> min{};
    std::optional<double> max{};
    bool integer{false};

    QString issue(double value) const;
};

struct Toggle
{
    bool defaultValue{false};
};

struct Text
{
    QString defaultValue{};
};

// Any other JSON value, such as a list or an object.
struct Json
{
    QJsonValue defaultValue{};
};

using ParameterKind = std::variant<Number, Toggle, Text, Json>;

/// @brief A setting of a method. The label defaults to the name.
struct Parameter
{
    QString name;
    QString label;
    ParameterKind kind;

    // Type and integrality only. Drafts can retain out-of-range values until graph validation.
    QString typeIssue(const QJsonValue& value) const;
};

/// @brief How a method may overlap others in a parallel run. A preview function runs on the calling thread
/// under the same rules.
struct Execution
{
    bool reentrant{false};   // methods that are not reentrant never overlap each other
    int threadLimit{1};      // threads one invocation may use itself
    QStringList exclusive{}; // methods sharing one of these names never overlap
};

/// @brief One way to run a step.
struct Method
{
    QString id;
    QString title;
    QList<Parameter> parameters;
    Operation run;
    Operation preview{};
    Execution execution{};
    qint64 version{1};
};

/// @brief A kind of node: its ports and the methods that can run it. With one output, a method returns that
/// output's value. With several, it returns an object keyed by port name.
struct Step
{
    QString id;
    QString title;
    QList<Port> inputs;
    QList<Port> outputs;
    QList<Method> methods;
    qint64 version{1};
};

// Drafts check supplied parameter types only. They may retain out-of-range values and incomplete wiring.
enum class DraftFields
{
    All,
    Integers
};

QString draftParameterIssue(const QList<Parameter>& parameters, const Object& saved,
                            DraftFields fields = DraftFields::All);

class Registry
{
  public:
    // Throws for a used ID and version, a step type or method without an ID or with a version below 1, or a
    // duplicate port, method or parameter.
    void add(Step step);
    const Step* step(Object ref) const;
    const Method* method(const Step* step, Object ref) const;

    // Check a standalone graph's structure and the first type error among known top-level methods.
    QString draftParameterIssue(const Object& graph, DraftFields fields = DraftFields::All) const;

    QList<Step> steps() const;

    void addOutputValidator(QString type, OutputValidator validator);
    bool hasOutputValidator(const QString& type) const;
    QString outputIssue(const QString& type, const QJsonValue& value) const;

  private:
    friend class ExecutionPlan;
    QMap<QString, Step> entries;
    QMap<QString, OutputValidator> outputValidators;
};

// Build an ID/version reference for a step type or method.
Object ref(QString id, qint64 version = 1);
const Port* findPort(const QList<Port>& ports, const QString& name); // null when there is none
QStringList portNames(const QList<Port>& ports);
QJsonValue defaultValue(const Parameter& parameter);
Object defaults(const Method& method); // {parameter name: default value}
} // namespace smartflow
