#pragma once
#include "graphTypes.h"
#include <QtCore/QStringList>

namespace smartflow
{
class Registry;
struct Step;
struct Method;
} // namespace smartflow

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
// Names of declared parameters whose saved value has the wrong JSON type or is out of range.
QStringList invalidParameters(const Method& method, const Object& saved);
} // namespace smartflow::detail
