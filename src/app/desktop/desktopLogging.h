#pragma once
#include <applog/session.h>
#ifdef SMARTFLOW_CRASH_REPORTS
#include <applog/crash/crashCapture.h>
#endif
#include <QString>

namespace smartflow::desktop
{
/// @brief Writes the desktop app's log file, and its crash reports when the build has them, while it exists.
///
/// A folder that cannot be written or a missing crash handler only means that there is no log or no report.
class DesktopLogging final
{
  public:
    explicit DesktopLogging(const QString& directory);
    ~DesktopLogging();
    Q_DISABLE_COPY_MOVE(DesktopLogging)

  private:
    applog::Session session;
#ifdef SMARTFLOW_CRASH_REPORTS
    applog::CrashCapture crashCapture; // ends before the session, so what it logs is recorded
#endif
};
} // namespace smartflow::desktop
