#pragma once
#include <smartflow/types.h>

namespace smartflow
{
// A standalone graph writes reusable definitions once in its components array. Loaded graphs
// embed the definitions they use so they do not depend on a project library.
Object graphForFile(Object graph);
Object graphFromFile(Object graph);
} // namespace smartflow
