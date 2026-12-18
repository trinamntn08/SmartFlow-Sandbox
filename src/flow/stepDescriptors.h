#pragma once
#include "graphTypes.h"
#include <QtCore/QMap>
#include <QtCore/QStringList>
#include <optional>

namespace smartflow
{
class Registry;
struct Step;
struct Implementation;
} // namespace smartflow

namespace smartflow::detail
{
struct InputPort
{
    QJsonValue schema; // A synthesized component may have a null schema for an unavailable port.
    bool optional{};
};

enum class OutputForm
{
    Single,
    Keyed
};

/// @brief Port declarations read from a registered or synthesized step type.
struct StepTypePorts
{
    QMap<QString, InputPort> inputs;
    QMap<QString, QJsonValue> outputs;
    QString primaryOutput;
    OutputForm outputForm{OutputForm::Single};
};

struct ParameterDeclaration
{
    QJsonValue defaultValue;
    std::optional<double> minimum;
    std::optional<double> maximum;
};

struct ExecutionPolicy
{
    bool reentrant{};
    int threadLimit{1};
    QStringList exclusive;

    int threads(int budget) const;
};

/// @brief Declared parameters and scheduling policy of an algorithm.
struct AlgorithmDescriptor
{
    QMap<QString, ParameterDeclaration> parameters;
    ExecutionPolicy execution;

    Object defaults() const;
    Object effectiveParameters(const Object& saved) const;
    QStringList invalidParameters(const Object& saved) const;
};

struct StepRegistration
{
    // Both pointers borrow from the registry.
    const Step* step{};
    const Implementation* implementation{};
};

StepTypePorts stepTypePorts(const Object& stepType);
AlgorithmDescriptor algorithmDescriptor(const Object& algorithm);
StepRegistration resolveRegistration(const Registry& registry, const VersionedReference& stepType,
                                     const VersionedReference& algorithm);
} // namespace smartflow::detail
