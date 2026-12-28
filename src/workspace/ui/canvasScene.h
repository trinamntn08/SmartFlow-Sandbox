#pragma once
#include <smartflow/types.h>
#include <QHash>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QStringList>

namespace smartflow
{
class Registry;

/// @brief Places the cards, ports and wires of one graph, in graph coordinates.
class CanvasScene final
{
  public:
    /// @brief The card of one step: its place, the text in its header and its ports from top to bottom.
    struct Card
    {
        QString id;
        QString title;
        QString subtitle;
        QPointF position; // the upper left corner
        QSizeF size;
        QStringList inputs;
        QStringList outputs;

        const QStringList& ports(bool output) const
        {
            return output ? outputs : inputs;
        }

        QRectF rect() const
        {
            return {position, size};
        }
    };

    /// @brief A wire with the IDs of the steps it joins.
    struct Wire
    {
        QString source;
        QString target;
        QPointF from;
        QPointF to;
    };

    explicit CanvasScene(const Registry& registry);
    // Shows this workspace, with every card at its saved position. Reads the step types again only when the graph
    // changed, so this is cheap enough to call before every use.
    void update(const Object& workspace);
    void move(const QString& node, QPointF position); // until the next update

    const QList<Card>& cards() const; // in drawing order: the last one is on top
    const Card* find(const QString& node) const; // or nullptr when the graph does not have it
    QList<Wire> wires() const;
    QRectF bounds() const;
    // Where the step is, or the origin when the graph does not have it.
    QPointF position(const QString& node) const;
    // Where a wire meets this port. A wire can name a port or a step that the graph does not have.
    QPointF anchor(const Object& port, bool output) const;

    Object portAt(QPointF point, bool output) const;
    QString cardAt(QPointF point) const;
    // The stops of the Tab key: each card as {node}, followed by its ports as {node, port, output}.
    QList<Object> keyboardParts() const;

  private:
    void readCards();

    const Registry& registry;
    Object graph; // the one the cards were read from
    QList<Card> cardList;
    QHash<QString, qsizetype> firstCards; // a damaged file can use an ID twice: wires go to the first card
};
} // namespace smartflow
