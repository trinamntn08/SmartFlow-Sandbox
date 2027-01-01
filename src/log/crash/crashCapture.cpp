#include "crashCapture.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QLoggingCategory>
#include <sentry.h>
#include <cstdlib>
#include <filesystem>

namespace smartflow::log
{
namespace
{
Q_LOGGING_CATEGORY(crashLog, "log.crash")

constexpr qint64 secondsPerDay{24 * 60 * 60};
// Room for ten reports of 10 MB. More than 128 MB would have no effect, because the handler has that limit itself.
constexpr size_t maxReportsSize{100 * 1024 * 1024};

QString handlerPath(const CrashOptions& options)
{
    if (!options.handler.isEmpty())
        return options.handler;
#ifdef Q_OS_WIN
    return QCoreApplication::applicationDirPath() + "/crashpad_handler.exe";
#else
    return QCoreApplication::applicationDirPath() + "/crashpad_handler";
#endif
}

// Windows needs the wide functions for names outside its code page. A path has the right character type on each system.
void setPaths(sentry_options_t* settings, const QString& directory, const QString& handler, const QString& attachment)
{
    const std::filesystem::path directoryPath{QFileInfo{directory}.filesystemAbsoluteFilePath()};
    const std::filesystem::path handlerPath{QFileInfo{handler}.filesystemAbsoluteFilePath()};
    const std::filesystem::path attachmentPath{QFileInfo{attachment}.filesystemAbsoluteFilePath()};
#ifdef Q_OS_WIN
    sentry_options_set_database_pathw(settings, directoryPath.c_str());
    sentry_options_set_handler_pathw(settings, handlerPath.c_str());
    if (!attachment.isEmpty())
        sentry_options_add_attachmentw(settings, attachmentPath.c_str());
#else
    sentry_options_set_database_path(settings, directoryPath.c_str());
    sentry_options_set_handler_path(settings, handlerPath.c_str());
    if (!attachment.isEmpty())
        sentry_options_add_attachment(settings, attachmentPath.c_str());
#endif
}

bool startHandler(const CrashOptions& options, const QString& handler)
{
    sentry_options_t* const settings{sentry_options_new()};
    // SENTRY_DSN and SENTRY_DEBUG in the environment must not change these two. With a server address, the handler
    // would send the dumps.
    sentry_options_set_dsn(settings, "");
    sentry_options_set_debug(settings, 0);
    sentry_options_set_auto_session_tracking(settings, 0);
    sentry_options_set_release(settings, (options.application + '@' + options.version).toUtf8().constData());
    setPaths(settings, options.directory, handler, options.attachment);
    // These limits replace the default ones, two days and 8 MB.
    sentry_options_set_cache_keep(settings, SENTRY_CACHE_KEEP_OFFLINE);
    sentry_options_set_cache_max_items(settings, static_cast<size_t>(options.keptReports));
    sentry_options_set_cache_max_age(settings, static_cast<time_t>(options.keptDays * secondsPerDay));
    sentry_options_set_cache_max_size(settings, maxReportsSize);
    return sentry_init(settings) == 0;
}

// Returns why there are no crash reports, or an empty text after a good start.
QString start(const CrashOptions& options)
{
    const QString handler{handlerPath(options)};
    const QString shownHandler{QDir::toNativeSeparators(handler)};
    const QString shownDirectory{QDir::toNativeSeparators(options.directory)};
    if (!QFileInfo{handler}.isFile() || !QFileInfo{handler}.isExecutable())
        return QString{"the program %1 is missing or cannot run"}.arg(shownHandler);
    if (!QDir{}.mkpath(options.directory))
        return QString{"cannot create the folder %1"}.arg(shownDirectory);
    if (!startHandler(options, handler))
        return QString{"%1 does not start with the folder %2"}.arg(shownHandler, shownDirectory);
    return {};
}

#ifdef Q_OS_WIN
// The C runtime ends the process without a crash report after a wrong parameter. abort() leaves one.
void abortOnInvalidParameter(const wchar_t*, const wchar_t*, const wchar_t*, unsigned, uintptr_t)
{
    std::abort();
}
#endif
} // namespace

CrashCapture::CrashCapture(const CrashOptions& options)
{
    const QString problem{start(options)};
    active = problem.isEmpty();
    if (!active)
    {
        qCWarning(crashLog).noquote() << "Crash reports are off:" << problem;
        return;
    }
#ifdef Q_OS_WIN
    previousHandler = _set_invalid_parameter_handler(abortOnInvalidParameter);
#endif
    if (sentry_get_crashed_last_run() == 1)
        qCWarning(crashLog).noquote() << "The previous run crashed. Its report is in"
                                      << QDir::toNativeSeparators(options.directory);
}

CrashCapture::~CrashCapture()
{
    if (!active)
        return;
#ifdef Q_OS_WIN
    _set_invalid_parameter_handler(previousHandler);
#endif
    sentry_close();
}

bool CrashCapture::isActive() const
{
    return active;
}
} // namespace smartflow::log
