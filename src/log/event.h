#pragma once
#include <QByteArray>
#include <QDateTime>
#include <QJsonObject>
#include <QString>

namespace smartflow::log
{
enum class Level
{
    Debug,
    Info,
    Warning,
    Error,
    Fatal
};

/// @brief One log entry, as it is written to the session file.
struct Event
{
    quint64 sequence{0}; // increases by one for each event of a session
    QDateTime time;      // UTC
    Level level{Level::Info};
    QString category;
    QString message;
    QString details;
    QJsonObject fields; // values to search for, such as a run ID
    QString file;       // source file name without its folder, or empty
    int line{0};
    QString function;
    quint64 thread{0};
};

// "debug", "info", "warning", "error" or "fatal".
QString levelName(Level level);
// One JSON object followed by a line break. Empty values are left out.
QByteArray toJsonLine(const Event& event);
} // namespace smartflow::log
