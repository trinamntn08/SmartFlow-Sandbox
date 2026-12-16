#include "workspaceHelpers.h"
#include <QSet>

namespace smartflow
{
QPointF freeSpot(const Object& positions, QPointF wanted, int count)
{
    auto taken{
        [&](QPointF at)
        {
            for (const QJsonValue& positionValue : positions)
            {
                const auto position{positionValue.toObject()};
                if (qAbs(position["x"].toDouble() - at.x()) < 198 && qAbs(position["y"].toDouble() - at.y()) < 140)
                    return true;
            }
            return false;
        }};
    for (;;)
    {
        bool occupied{false};
        for (int i{0}; i < count && !occupied; ++i)
            occupied = taken(wanted + QPointF(226 * i, 0));
        if (!occupied)
            return wanted;
        wanted.ry() += 156;
    }
}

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
    QString id{base};
    for (int i{2}; used(id); ++i)
        id = base + "-" + QString::number(i);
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
