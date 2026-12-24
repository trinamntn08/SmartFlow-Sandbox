#include "jsonFile.h"
#include "../internal.h"
#include <QFile>
#include <QJsonDocument>

namespace smartflow::detail
{
QByteArray readJsonBytes(const QString& path)
{
    QFile file{path};
    if (!file.open(QIODevice::ReadOnly))
        fail(file.errorString());
    const qint64 size{file.size()};
    if (size < 0)
        fail(file.errorString());
    if (size > maxJsonFileBytes)
        fail("Choose a JSON file of at most 16 MiB.");
    const QByteArray bytes{file.read(size)};
    if (file.error() != QFileDevice::NoError)
        fail(file.errorString());
    if (bytes.size() != size || !file.atEnd())
        fail("The JSON file changed while it was being read.");
    return bytes;
}

Object parseJsonObject(const QByteArray& bytes)
{
    QJsonParseError error;
    const QJsonDocument parsed{QJsonDocument::fromJson(bytes, &error)};
    if (error.error != QJsonParseError::NoError)
        fail("Unreadable JSON file: " + error.errorString());
    if (!parsed.isObject())
        fail("Unreadable JSON file: expected an object ({...}) at the top level, not a list or a single value.");
    return parsed.object();
}
} // namespace smartflow::detail
