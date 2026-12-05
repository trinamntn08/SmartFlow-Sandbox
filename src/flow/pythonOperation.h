#pragma once
#include "stepRegistry.h"
#include <QtCore/QString>

namespace smartflow
{
// Entry paths come from the trusted host registry, never from graph data.
Operation pythonOperation(QString interpreter, QString worker, QString moduleFile, QString function);
} // namespace smartflow
