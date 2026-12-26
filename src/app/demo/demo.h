#pragma once
#include <smartflow/stepRegistry.h>

namespace demo
{
void addNumberSteps(smartflow::Registry& registry);

// The demo methods keep no shared state, so several may run at once.
smartflow::Method reentrantMethod(QString id, QString title, QList<smartflow::Parameter> parameters,
                                  smartflow::Operation run);
} // namespace demo
