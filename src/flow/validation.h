#pragma once
#include <smartflow/types.h>
#include <QtCore/QString>
#include <QtCore/QStringList>

namespace smartflow
{
class Registry;

// Validate registered graph wiring before running or accepting an edit.
QString wireIssue(const Object& graph, const Registry&, Object from, Object to);
QStringList validate(const Object& graph, const Registry&);
} // namespace smartflow
