#pragma once
#include <smartflow/types.h>

namespace smartflow::detail
{
// Projects a graph and its saved view into workspace JSON before defaults and validation.
Object storedWorkspace(const Object& project, const QJsonValue& graph);
} // namespace smartflow::detail
