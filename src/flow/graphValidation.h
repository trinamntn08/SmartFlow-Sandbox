#pragma once
#include "graphFlattening.h"
#include "stepDescriptors.h"

namespace smartflow::detail
{
struct ResolvedStep
{
    StepRegistration registration;
    StepTypePorts ports;
    AlgorithmDescriptor algorithm;
};

/// @brief Compilation inputs produced alongside diagnostics, borrowing from the supplied registry.
struct ValidatedGraph
{
    FlattenedGraph flat;
    QHash<QPair<NodeId, NodeId>, ResolvedStep> declarations; // (instance or empty, local node)
};

QStringList validateGraph(const Object& graph, const Registry& registry, ValidatedGraph* result);
} // namespace smartflow::detail
