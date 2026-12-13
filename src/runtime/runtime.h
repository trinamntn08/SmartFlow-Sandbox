#pragma once
#include <smartflow/stepRegistry.h>

namespace runtime
{
QString prefix();
QString python();
QString worker();
void addPython(smartflow::Registry& registry, const smartflow::Object& descriptor, const smartflow::Array& algorithms,
               QString interpreter);
} // namespace runtime
