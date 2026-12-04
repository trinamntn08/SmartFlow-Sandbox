#pragma once
#include "registry.h"
#include <QtCore/QString>

namespace smartflow
{
// Entry paths come from the trusted host registry, never from a graph document.
Operation pythonOperation(QString interpreter, QString worker, QString moduleFile, QString function);
} // namespace smartflow
