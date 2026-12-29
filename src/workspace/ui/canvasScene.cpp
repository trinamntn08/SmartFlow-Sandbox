#include "canvasScene.h"
#include "../cardGeometry.h"
#include "../workspaceView.h"
#include "displayText.h"
#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <smartflow/stepRegistry.h>

namespace smartflow
{
// The area around a port that takes the mouse: more of the card than of the canvas beside it.
static constexpr double portReachInside{47};
static constexpr double portReachOutside{7};
static constexpr double portReachAbove{10};

CanvasScene::CanvasScene(const Registry& registry) : registry(registry) {}

void CanvasScene::update(const Object& workspace)
{
    // An unchanged graph shares its data with the last one, so comparing them is a pointer check. An equal copy is
    // compared by value once and then kept, which makes the next comparison a pointer check again.
    const auto next{workspace["graph"].toObject()};
    const bool changed{next != graph};
    graph = next;
    if (changed)
        readCards();
    const Object positions{workspace_view::positions(workspace)};
    for (Card& card : cardList)
    {
        const auto point{positions.value(card.id).toObject()};
        card.position = {point["x"].toDouble(), point["y"].toDouble()};
    }
}

void CanvasScene::readCards()
{
    cardList.clear();
    firstCards.clear();
    for (const QJsonValue& value : graph["nodes"].toArray())
    {
        const auto node{value.toObject()};
        Card card;
        card.id = node["id"].toString();
        // The card names the step and its method, or the component and that it is one. A step this
        // registry does not know keeps the IDs it was saved with.
        card.title = stepTitle(stepOf(registry, node), node);
        card.subtitle = methodOf(registry, node).value_or(Method{}).title;
        if (card.subtitle.isEmpty())
        {
            if (isInstance(node))
                card.subtitle = "Component";
            else
                card.subtitle = node["algorithm"].toObject().value("id").toString();
        }
        card.inputs = card::ports(registry, graph, node, false);
        card.outputs = card::ports(registry, graph, node, true);
        card.size = card::size(qMax(card.inputs.size(), card.outputs.size()));
        if (!firstCards.contains(card.id))
            firstCards.insert(card.id, cardList.size());
        cardList.append(card);
    }
}

void CanvasScene::move(const QString& node, QPointF position)
{
    for (Card& card : cardList)
        if (card.id == node)
            card.position = position;
}

const QList<CanvasScene::Card>& CanvasScene::cards() const
{
    return cardList;
}

QList<CanvasScene::Wire> CanvasScene::wires() const
{
    QList<Wire> wires;
    for (const QJsonValue& value : graph["edges"].toArray())
    {
        const auto edge{value.toObject()};
        const auto source{edge["from"].toObject()};
        const auto target{edge["to"].toObject()};
        wires.append(
            {source["node"].toString(), target["node"].toString(), anchor(source, true), anchor(target, false)});
    }
    return wires;
}

QRectF CanvasScene::bounds() const
{
    QRectF bounds;
    for (const Card& card : cardList)
        bounds |= card.rect();
    return bounds;
}

const CanvasScene::Card* CanvasScene::find(const QString& node) const
{
    const qsizetype index{firstCards.value(node, -1)};
    return index < 0 ? nullptr : &cardList[index];
}

QPointF CanvasScene::position(const QString& node) const
{
    const Card* card{find(node)};
    return card ? card->position : QPointF{};
}

QPointF CanvasScene::anchor(const Object& port, bool output) const
{
    const Card* card{find(port["node"].toString())};
    if (!card)
        return card::portOffset(0, output);
    const qsizetype row{card->ports(output).indexOf(port["port"].toString())};
    return card->position + card::portOffset(qMax(qsizetype(0), row), output);
}

Object CanvasScene::portAt(QPointF point, bool output) const
{
    const QPointF corner{output ? -portReachInside : -portReachOutside, -portReachAbove};
    const QSizeF reach{portReachInside + portReachOutside, card::portRowHeight};
    for (const Card& card : cardList)
        for (const QString& name : card.ports(output))
        {
            const Object port{endpoint(card.id, name)};
            if (QRectF(anchor(port, output) + corner, reach).contains(point))
                return port;
        }
    return {};
}

QString CanvasScene::cardAt(QPointF point) const
{
    for (qsizetype i{cardList.size()}; i > 0; --i)
        if (cardList[i - 1].rect().contains(point))
            return cardList[i - 1].id;
    return {};
}

QList<Object> CanvasScene::keyboardParts() const
{
    QList<Object> parts;
    for (const Card& card : cardList)
    {
        parts.append(Object{{"node", card.id}});
        for (bool output : {false, true})
            for (const QString& name : card.ports(output))
            {
                Object port{endpoint(card.id, name)};
                port["output"] = output;
                parts.append(port);
            }
    }
    return parts;
}
} // namespace smartflow
