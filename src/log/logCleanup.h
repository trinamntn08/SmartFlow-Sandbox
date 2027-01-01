#pragma once
#include "session.h"
#include <QString>

namespace smartflow::log
{
// "<application>-<UTC time>-<process>", which starts the name of each file of a session. A process never gets the same
// name twice.
QString newSessionName(const QString& application);
// Held while one process cleans the folder.
QString cleanupLockFile(const QString& directory, const QString& application);
// Deletes the sessions of this application that are too old, then the oldest ones until the folder is small enough.
// Also deletes locks that stayed without any other file.
// Leaves out sessions that are still running and files with any other name. Does nothing while another process cleans.
void cleanLogFolder(const QString& directory, const QString& application, const LogLimits& limits);
} // namespace smartflow::log
