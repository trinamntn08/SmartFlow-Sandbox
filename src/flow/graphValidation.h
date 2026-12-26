#pragma once
#include "graphFlattening.h"
#include "stepRegistration.h"

namespace smartflow::detail
{
/// @brief Compilation inputs produced alongside diagnostics, borrowing from the supplied registry.
struct ValidatedGraph
{
    FlattenedGraph flat;
    QHash<QPair<NodeId, NodeId>, StepRegistration> registrations; // (instance or empty, local node)
};

QStringList validateGraph(const Object& graph, const Registry& registry, ValidatedGraph* result);
} // namespace smartflow::detail
