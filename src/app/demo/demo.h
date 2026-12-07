#pragma once
#include <smartflow/stepRegistry.h>

namespace demo
{
QString prefix();
QString python();
QString worker();
smartflow::Registry registry();
void addImageSteps(smartflow::Registry& registry);
void addPython(smartflow::Registry&, const smartflow::Object& descriptor, const smartflow::Array& algorithms,
               QString interpreter);
} // namespace demo
