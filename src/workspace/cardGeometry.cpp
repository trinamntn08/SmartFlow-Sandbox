#include "cardGeometry.h"
#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <smartflow/stepRegistry.h>

namespace smartflow
{
QStringList card::ports(const Registry& registry, const Object& graph, const Object& node, bool output)
{
    const std::optional<Step> step{stepOf(registry, node)};
    if (step)
        return portNames(output ? step->outputs : step->inputs);
    QStringList names;
    for (const QJsonValue& edgeValue : graph["edges"].toArray())
    {
        const auto connection{edgeValue.toObject()[output ? "from" : "to"].toObject()};
        if (connection["node"] == node["id"])
            names << connection["port"].toString();
    }
    names.removeDuplicates();
    return names;
}

QSizeF card::size(const Registry& registry, const Object& graph, const Object& node)
{
    return size(qMax(ports(registry, graph, node, false).size(), ports(registry, graph, node, true).size()));
}

QList<QRectF> card::placed(const Registry& registry, const Object& graph, const Object& positions)
{
    QList<QRectF> cards;
    for (const QJsonValue& value : graph["nodes"].toArray())
    {
        const auto node{value.toObject()};
        const auto point{positions.value(node["id"].toString()).toObject()};
        cards << QRectF(QPointF{point["x"].toDouble(), point["y"].toDouble()}, size(registry, graph, node));
    }
    return cards;
}

static bool tooClose(const QRectF& first, const QRectF& second)
{
    const QRectF& upper{first.y() <= second.y() ? first : second};
    const QRectF& lower{first.y() <= second.y() ? second : first};
    return qAbs(first.x() - second.x()) < card::width + card::gap &&
           lower.y() - upper.y() < qMax(card::rowClearance, upper.height() + card::gap);
}

QPointF card::freeSpot(const QList<QRectF>& cards, QPointF wanted, const QList<QSizeF>& added)
{
    auto occupied{[&]
                  {
                      for (int i{0}; i < added.size(); ++i)
                          for (const QRectF& other : cards)
                              if (tooClose({wanted + QPointF(columnStep * i, 0), added[i]}, other))
                                  return true;
                      return false;
                  }};
    while (occupied())
        wanted.ry() += rowStep;
    return wanted;
}
} // namespace smartflow
