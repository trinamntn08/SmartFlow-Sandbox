#pragma once
#include <smartflow/types.h>
#include <QPointF>
#include <QString>
#include <functional>

namespace smartflow
{
// A free place for count cards in a row: the wanted point, moved down until nothing is in the way.
QPointF freeSpot(const Object& positions, QPointF wanted, int count = 1);
// An ID made from a title: lowercase, with a dash for every character an ID cannot hold.
QString slug(QString text, QString fallback);
QString unusedId(QString base, const std::function<bool(const QString&)>& used);
} // namespace smartflow
