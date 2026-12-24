#pragma once
#include "graphView.h"
#include <QStringList>
#include <optional>

namespace smartflow::detail
{
/// @brief One entry per outer node, with control overrides applied to usable component bodies.
using ComponentBodies = QList<std::optional<GraphView>>;

/// @brief Flattens component instances for execution and retains their controlled bodies for validation.
struct FlattenedGraph
{
    Object graph;
    Object scopes;
    QStringList issues;
    ComponentBodies bodies;
};

FlattenedGraph flattenGraph(const GraphView& graph);
} // namespace smartflow::detail
