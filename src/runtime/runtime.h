#pragma once
#include <smartflow/stepRegistry.h>

namespace runtime
{
QString prefix();
QString python();
QString worker();
// Registers a Python step. step is {id, version, title, inputs, outputs} with ports as {name, type, optional}.
// methods is [{method: {id, version, title, parameters, execution}, module, function}] with parameters as
// {name, label, default, min, max}. Throws for a missing or unknown key, and for a module or function that is
// not text or is empty.
void addPython(smartflow::Registry& registry, const smartflow::Object& step, const smartflow::Array& methods,
               QString interpreter);
} // namespace runtime
