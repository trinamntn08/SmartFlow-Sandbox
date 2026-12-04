#pragma once
#include "types.h"
#include <QtCore/QString>
#include <QtCore/QStringList>

namespace smartflow
{
class Registry;

// Helpers for building and checking version-1 graphs.
Object endpoint(QString node, QString port);
Object findNode(const Object& graph, QString id);
QString structureIssue(const Object& graph);

// Descriptors of any node: the registry's for a step, the exposed interface for an instance. Empty when
// the registration is unavailable or the component is invalid.
Object contractOf(const Registry&, const Object& node);
Object algorithmOf(const Registry&, const Object& node);

// Validate registered graph wiring before running or accepting an edit.
QString wireIssue(const Object& graph, const Registry&, Object from, Object to);
QStringList validate(const Object& graph, const Registry&);
} // namespace smartflow
