#include "desktopLogging.h"
#include <QLoggingCategory>

namespace smartflow::desktop
{
namespace
{
constexpr const char* applicationName{"smartflow-sandbox"};

applog::SessionOptions sessionOptions(const QString& directory)
{
    applog::SessionOptions options;
    options.application = applicationName;
    options.version = SMARTFLOW_VERSION;
    options.directory = directory;
    // The workspace sends a failed step's traceback as part of the message.
    options.limits.messageLength = options.limits.detailsLength;
    return options;
}

#ifdef SMARTFLOW_CRASH_REPORTS
applog::CrashOptions crashOptions(const QString& directory, const QString& tailFile)
{
    applog::CrashOptions options;
    options.application = applicationName;
    options.version = SMARTFLOW_VERSION;
    options.directory = directory + "/crashes";
    options.attachment = tailFile;
    return options;
}
#endif
} // namespace

DesktopLogging::DesktopLogging(const QString& directory)
    : session{sessionOptions(directory)}
#ifdef SMARTFLOW_CRASH_REPORTS
      ,
      crashCapture{crashOptions(directory, session.tailFile())}
#endif
{
    // The workspace library logs only warnings and errors by default. QT_LOGGING_RULES has priority over this rule.
    QLoggingCategory::setFilterRules("smartflow.workspace.info=true");
}

DesktopLogging::~DesktopLogging()
{
    QLoggingCategory::setFilterRules({});
}
} // namespace smartflow::desktop
