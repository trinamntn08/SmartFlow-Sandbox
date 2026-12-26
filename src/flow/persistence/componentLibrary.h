#pragma once
#include <smartflow/types.h>
#include <QtCore/QStringList>

namespace smartflow::detail
{
// Collect a complete project library and resolve references in its in-memory graphs.
Object joinProjectComponents(Object project, QStringList* notices = nullptr);
Object addProjectComponent(Object project, const Object& definition);
} // namespace smartflow::detail
