#pragma once
#include "graphTypes.h"
#include "stepRegistry.h"

namespace smartflow::detail
{
/// @brief The registered step and method of a node, null when unavailable. Both borrow from the registry.
struct StepRegistration
{
    const Step* step{};
    const Method* method{};
};

StepRegistration resolveRegistration(const Registry& registry, const VersionedReference& stepType,
                                     const VersionedReference& method);

// The method's defaults, replaced by the saved values.
Object effectiveParameters(const Method& method, const Object& saved);
QStringList parameterIssues(const QList<Parameter>& parameters, const Object& saved, const QString& prefix,
                            std::optional<DraftFields> draft);

inline QStringList parameterIssues(const Method& method, const Object& saved, const QString& prefix)
{
    return parameterIssues(method.parameters, saved, prefix, std::nullopt);
}
} // namespace smartflow::detail
