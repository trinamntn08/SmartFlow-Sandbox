#pragma once
#include <smartflow/types.h>
#include <QtCore/QString>

namespace smartflow
{
// Helpers for building and checking version-1 graphs.
Object endpoint(QString node, QString port);
Object findNode(const Object& graph, QString id);
QString structureIssue(const Object& graph);
} // namespace smartflow
