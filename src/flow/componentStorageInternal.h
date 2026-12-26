#pragma once
#include <smartflow/types.h>
#include <QtCore/QStringList>

namespace smartflow::detail
{
void collectGraphComponents(Array& graphs, Array& definitions, QStringList* notices, const Object* added);

// Remove definitions that have already been collected in the surrounding file's library.
Object graphWithComponentReferences(Object graph);

// Read reference-only graphs directly from a project file, while respecting graph-local definitions.
Object embedProjectComponents(Object graph, const Array& library, bool preserveOpaque = false);
} // namespace smartflow::detail
