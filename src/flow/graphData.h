#pragma once
#include <smartflow/types.h>
#include <QtCore/QString>

namespace smartflow
{
inline constexpr int graphSchemaVersion{2};
inline constexpr int graphNodeLimit{64};
inline constexpr int graphEdgeLimit{256};
inline constexpr int graphStepLimit{1024};

// Helpers for building and checking graphs.
Object endpoint(QString node, QString port);
Object findNode(const Object& graph, QString id);
QString structureIssue(const Object& graph);
} // namespace smartflow
