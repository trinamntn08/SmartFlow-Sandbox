#pragma once
#include <smartflow/stepRegistry.h>
#include <QList>
#include <QRectF>
#include <QStringList>

// The size of a step's card and the places of new cards, in graph coordinates.
namespace smartflow::card
{
inline constexpr double width{188};
inline constexpr double headerHeight{48}; // the title and the algorithm, above the ports
inline constexpr double portRowHeight{21};
inline constexpr double footerHeight{10}; // below the last port

inline constexpr double columnStep{226};   // from a new card to the next one beside it
inline constexpr double rowStep{156};      // from a card to a new one below it
inline constexpr double gap{10};           // the least space between a new card and any other
inline constexpr double rowClearance{140}; // the least distance between the tops of cards of ordinary height

// A card without ports keeps the height of one row.
inline QSizeF size(qsizetype portRows)
{
    return {width, headerHeight + portRowHeight * qMax(qsizetype(1), portRows) + footerHeight};
}

// Where the port in this row meets the card's edge, from the card's corner.
inline QPointF portOffset(qsizetype row, bool output)
{
    return {output ? width : 0, headerHeight + portRowHeight * (row + .5)};
}

// The ports a node shows: those its step type declares, or those wired to it when its step is not registered.
QStringList ports(const Registry& registry, const Object& graph, const Object& node, bool output);
QSizeF size(const Registry& registry, const Object& graph, const Object& node);
QList<QRectF> placed(const Registry& registry, const Object& graph, const Object& positions);

// A free place for new cards in a row: the wanted point, moved down until no other card is in the way.
QPointF freeSpot(const QList<QRectF>& cards, QPointF wanted, const QList<QSizeF>& added);
} // namespace smartflow::card
