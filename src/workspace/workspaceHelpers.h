#pragma once
#include <smartflow/types.h>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <functional>

namespace smartflow
{
// An ID made from a title: lowercase, with a dash for every character an ID cannot hold.
QString slug(QString text, QString fallback);
QString unusedId(QString base, const std::function<bool(const QString&)>& used);
QString ambiguousNodeIssue(const Object& graph, const QStringList& targets);
} // namespace smartflow
