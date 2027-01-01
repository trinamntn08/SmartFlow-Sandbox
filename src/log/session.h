#pragma once
#include "event.h"
#include <QString>
#include <chrono>
#include <functional>
#include <memory>

namespace smartflow::log
{
/// @brief How much a session writes and what is kept in the log folder.
struct LogLimits
{
    qsizetype messageLength{2048};
    qsizetype detailsLength{8192};
    qsizetype queuedEvents{8192};
    qsizetype queuedBytes{16 * 1024 * 1024};
    qsizetype reservedForWarnings{2048}; // extra places that only warnings and errors may use
    qint64 partBytes{10 * 1024 * 1024};
    int partsPerSession{5};
    qint64 tailBytes{256 * 1024};
    qint64 folderBytes{200 * 1024 * 1024};
    int folderDays{30};
    std::chrono::milliseconds retryInterval{std::chrono::minutes{1}}; // after the file could not be written
};

/// @brief What an application chooses when it starts a log session.
struct SessionOptions
{
    QString application; // starts each file name, so use letters, digits, dots and hyphens
    QString version;
    QString directory; // created when it is missing
    LogLimits limits;
    // Sees each event after its text was limited and redacted. Runs on the logging thread without a lock held.
    // What it logs itself is not recorded. It must not end the session, which waits for it.
    std::function<void(const Event&)> observer;
};

/// @brief Records Qt messages and structured events in a file while it exists. Only an application creates one.
///
/// It installs the Qt message handler, passes each message on to the previous handler, and restores that handler at the
/// end. A handler that was installed later stays, and can still pass its messages on to this one. After a fatal message
/// it calls std::abort(). A folder or disk that cannot be written never throws. A second session at the same time
/// throws std::logic_error.
class Session final
{
  public:
    explicit Session(SessionOptions options);
    ~Session();
    Q_DISABLE_COPY_MOVE(Session)

    // Waits until everything logged before the call is in the file. False after the timeout or without a file.
    bool flush(std::chrono::milliseconds timeout = std::chrono::seconds{2});
    QString currentFile() const; // empty while no file could be opened
    QString tailFile() const;    // empty when the tail could not be created

  private:
    struct Private;
    std::unique_ptr<Private> d;
};

// Records a structured event in the running session. Without a session it does nothing.
void write(Level level, const QString& category, const QString& message, const QString& details = {},
           const QJsonObject& fields = {});
} // namespace smartflow::log
