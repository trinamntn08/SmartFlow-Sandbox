#include "event.h"
#include <QJsonDocument>

namespace smartflow::log
{
QString levelName(Level level)
{
    switch (level)
    {
    case Level::Debug:
        return "debug";
    case Level::Info:
        return "info";
    case Level::Warning:
        return "warning";
    case Level::Error:
        return "error";
    case Level::Fatal:
        return "fatal";
    }
    return {};
}

QByteArray toJsonLine(const Event& event)
{
    QJsonObject line{{"sequence", qint64(event.sequence)},
                     {"time", event.time.toString(Qt::ISODateWithMs)},
                     {"level", levelName(event.level)}};
    const auto addText{[&line](const char* name, const QString& value)
                       {
                           if (!value.isEmpty())
                               line.insert(QLatin1StringView{name}, value);
                       }};
    addText("category", event.category);
    addText("message", event.message);
    addText("details", event.details);
    if (!event.fields.isEmpty())
        line.insert("fields", event.fields);
    addText("file", event.file);
    if (event.line > 0)
        line.insert("line", event.line);
    addText("function", event.function);
    if (event.thread != 0)
        line.insert("thread", qint64(event.thread));
    return QJsonDocument{line}.toJson(QJsonDocument::Compact) + '\n';
}
} // namespace smartflow::log
