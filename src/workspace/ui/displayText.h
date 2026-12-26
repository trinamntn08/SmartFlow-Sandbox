#pragma once
#include <smartflow/types.h>
#include <QJsonValue>
#include <QString>
#include <QStringList>
#include <optional>

namespace smartflow
{
struct Step;

// The name shown for a step or an instance. A step this registry does not know keeps its saved name.
QString stepTitle(const std::optional<Step>& step, const Object& node);
// A value as JSON, for a field that edits it. Nothing for an undefined value.
QString jsonText(const QJsonValue& value);
// A value to read: a PNG image by its size, any other value as JSON.
QString valueText(const QJsonValue& value);
// Progress through a run, for example "3/5 steps".
QString stepCount(int completed, int total);
// Issues to read where there is little room: the first three, one per line, and how many more there are.
QString issueSummary(const QStringList& issues);
} // namespace smartflow
