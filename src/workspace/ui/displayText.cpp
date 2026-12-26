#include "displayText.h"
#include <smartflow/component.h>
#include <smartflow/stepRegistry.h>
#include <QJsonDocument>

namespace smartflow
{
QString stepTitle(const std::optional<Step>& step, const Object& node)
{
    if (step && !step->title.isEmpty())
        return step->title;
    if (isInstance(node))
        return componentOf(node).value("title").toString("Component");
    return node["stepType"].toObject().value("id").toString();
}

QString jsonText(const QJsonValue& value)
{
    if (value.isUndefined())
        return {};
    const QByteArray json{QJsonDocument(Array{value}).toJson(QJsonDocument::Compact)};
    return QString::fromUtf8(json.mid(1, json.size() - 2));
}

QString valueText(const QJsonValue& value)
{
    const auto image{value.toObject()};
    const auto width{image.value("width").toInteger()};
    const auto height{image.value("height").toInteger()};
    if (image.size() == 4 && image.value("format") == "png" && width > 0 && height > 0 &&
        image.value("data").toString().startsWith("iVBORw0KGgo"))
        return QString("PNG image · %1 × %2 pixels").arg(width).arg(height);
    return jsonText(value);
}

QString stepCount(int completed, int total)
{
    return QString("%1/%2 %3").arg(completed).arg(total).arg(total == 1 ? "step" : "steps");
}

QString issueSummary(const QStringList& issues)
{
    constexpr qsizetype shown{3};
    const qsizetype more{issues.size() - shown};
    if (more <= 0)
        return issues.join('\n');
    return issues.first(shown).join('\n') + QString("\n…and %1 more %2").arg(more).arg(more == 1 ? "issue" : "issues");
}
} // namespace smartflow
