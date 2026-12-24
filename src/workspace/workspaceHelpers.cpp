#include "workspaceHelpers.h"
#include <QSet>

namespace smartflow
{
QString slug(QString text, QString fallback)
{
    QString out;
    for (QChar character : text.trimmed().toLower())
    {
        bool plain{(character >= 'a' && character <= 'z') || (character >= '0' && character <= '9') ||
                   character == '_' || character == '.'};
        if (plain)
            out += character;
        else if (!out.isEmpty() && !out.endsWith('-'))
            out += '-'; // one dash for a run of other characters
    }
    while (!out.isEmpty() && !out[0].isLetterOrNumber())
        out.remove(0, 1);
    out = out.left(60); // leaves room for a suffix within the 80 characters of an ID
    while (out.endsWith('-'))
        out.chop(1);
    return out.isEmpty() ? fallback : out;
}

QString unusedId(QString base, const std::function<bool(const QString&)>& used)
{
    constexpr qsizetype maxIdLength{80};
    QString id{base.left(maxIdLength)};
    for (int i{2}; used(id); ++i)
    {
        const QString suffix{"-" + QString::number(i)};
        id = base.left(maxIdLength - suffix.size()) + suffix;
    }
    return id;
}

QString ambiguousNodeIssue(const Object& graph, const QStringList& targets)
{
    QSet<QString> seen;
    for (const QJsonValue& value : graph["nodes"].toArray())
    {
        const QString id{value.toObject()["id"].toString()};
        if (!targets.contains(id))
            continue;
        if (seen.contains(id))
            return QString("Step ID \"%1\" occurs more than once in this graph.").arg(id);
        seen.insert(id);
    }
    return {};
}
} // namespace smartflow
