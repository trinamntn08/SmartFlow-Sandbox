#include "logCleanup.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QLockFile>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QTimeZone>
#include <algorithm>
#include <chrono>
#include <mutex>

namespace smartflow::log
{
using namespace std::chrono_literals;

namespace
{
constexpr std::chrono::minutes longestCleanup{10};
constexpr std::chrono::minutes longestLockStart{1};

struct SessionFiles
{
    QString name;
    QFileInfoList files;
    qint64 changed{0}; // the last change of the newest file, in milliseconds

    bool hasOnlyLock() const
    {
        return files.size() == 1 && files[0].suffix() == "lock";
    }
};

QList<SessionFiles> findSessions(const QDir& folder, const QString& application)
{
    // The same form as in newSessionName(), followed by the endings of LogWriter's files.
    const QRegularExpression pattern{QRegularExpression::anchoredPattern(
        '(' + QRegularExpression::escape(application) + R"(-\d{8}T\d{9}Z-\d+)(-\d+\.jsonl|\.tail|\.lock))")};
    QHash<QString, SessionFiles> sessions;
    for (const QFileInfo& file : folder.entryInfoList(QDir::Files))
    {
        const QRegularExpressionMatch match{pattern.match(file.fileName())};
        if (!match.hasMatch())
            continue;
        SessionFiles& session{sessions[match.captured(1)]};
        session.name = match.captured(1);
        session.files.append(file);
        session.changed = std::max(session.changed, file.lastModified().toMSecsSinceEpoch());
    }
    return sessions.values();
}

// The number of bytes that are gone. Zero for a running session, which holds its lock.
qint64 removeSession(const QDir& folder, const SessionFiles& session)
{
    const QString lockPath{folder.filePath(session.name + ".lock")};
    QLockFile lock{lockPath};
    // The process number in the lock tells whether the session still runs, which can be for days. A lock that could not
    // be written has no number, so only its age tells.
    lock.setStaleLockTime(QFileInfo{lockPath}.size() == 0 ? longestLockStart : 0ms);
    if (QFile::exists(lockPath) && !lock.tryLock(0))
        return 0;
    qint64 removed{0};
    for (const QFileInfo& file : session.files)
        if (file.filePath() != lockPath && QFile::remove(file.filePath()))
            removed += file.size();
    return removed;
}
} // namespace

QString newSessionName(const QString& application)
{
    static std::mutex mutex;
    static qint64 last{0};
    const std::lock_guard guard{mutex};
    last = std::max(QDateTime::currentMSecsSinceEpoch(), last + 1);
    const QDateTime start{QDateTime::fromMSecsSinceEpoch(last, QTimeZone::UTC)};
    return application + '-' + start.toString("yyyyMMdd'T'HHmmsszzz'Z'") + '-' +
           QString::number(QCoreApplication::applicationPid());
}

QString cleanupLockFile(const QString& directory, const QString& application)
{
    return QDir{directory}.filePath(application + "-cleanup.lock");
}

void cleanLogFolder(const QString& directory, const QString& application, const LogLimits& limits)
{
    const QDir folder{directory};
    if (directory.isEmpty() || !folder.exists()) // an empty name would be the working directory
        return;
    // A file without content instead of a QLockFile, which cannot lock on a full disk and then stays locked.
    QFile lock{cleanupLockFile(directory, application)};
    const std::chrono::milliseconds age{QDateTime::currentDateTimeUtc() - QFileInfo{lock}.lastModified()};
    // Its process was stopped. The date is in the future when the clock was set back after that.
    if (std::chrono::abs(age) > longestCleanup)
        lock.remove();
    if (!lock.open(QIODevice::WriteOnly | QIODevice::NewOnly))
        return;
    const auto unlock{qScopeGuard([&lock] { lock.remove(); })};

    QList<SessionFiles> sessions{findSessions(folder, application)};
    std::sort(sessions.begin(), sessions.end(),
              [](const SessionFiles& a, const SessionFiles& b) { return a.changed < b.changed; });
    qint64 total{0};
    for (const SessionFiles& session : sessions)
        for (const QFileInfo& file : session.files)
            total += file.size();
    const qint64 oldest{QDateTime::currentDateTimeUtc().addDays(-limits.folderDays).toMSecsSinceEpoch()};
    for (const SessionFiles& session : sessions)
        if (session.changed < oldest || total > limits.folderBytes || session.hasOnlyLock())
            total -= removeSession(folder, session);
}
} // namespace smartflow::log
