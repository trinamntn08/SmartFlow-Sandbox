#pragma once
#include "graphView.h"
#include "stepDescriptors.h"
#include <optional>

namespace smartflow::detail
{
/// @brief One entry per outer node, with control overrides applied to usable component bodies.
using ComponentBodies = QList<std::optional<GraphView>>;

Object flattenGraph(const GraphView& graph, ComponentBodies* bodies);

struct ResolvedStep
{
    StepRegistration registration;
    StepTypePorts ports;
    AlgorithmDescriptor algorithm;
};

/// @brief Compilation inputs produced alongside diagnostics, borrowing from the supplied registry.
struct ValidatedGraph
{
    Object flat;
    QHash<QPair<NodeId, NodeId>, ResolvedStep> declarations; // (instance or empty, local node)
};

QStringList validateGraph(const Object& graph, const Registry& registry, ValidatedGraph* result);
} // namespace smartflow::detail
