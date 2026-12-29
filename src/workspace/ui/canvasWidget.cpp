#include "canvasWidget.h"
#include "../../flow/execution/runStatus.h"
#include "../../flow/persistence/projectView.h"
#include "../../flow/graphTypes.h"
#include "../cardGeometry.h"
#include "../workspaceView.h"
#include "layoutMetrics.h"
#include "workspaceViewerPanel.h"
#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <smartflow/stepRegistry.h>
#include <QAccessible>
#include <QFontMetrics>
#include <QHash>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <utility>

namespace smartflow
{
namespace view_keys = detail::project_view;

static QPointF point(Object value)
{
    return {value["x"].toDouble(), value["y"].toDouble()};
}

CanvasWidget::CanvasWidget(const Registry& sourceRegistry, Object initialWorkspace, QWidget* parent)
    : QWidget(parent), registry(sourceRegistry), workspace(std::move(initialWorkspace)), scene(registry)
{
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName("Graph canvas");
    setObjectName("canvas");
    setMouseTracking(true);
    scene.update(workspace);
}

double CanvasWidget::scale() const
{
    return gesture.phase == Phase::Pan
               ? gesture.panScale
               : workspace.value(view_keys::viewportKey).toObject()["scale"].toDouble(view_keys::defaultZoom);
}

QPointF CanvasWidget::translation() const
{
    return gesture.phase == Phase::Pan ? gesture.offset : point(workspace.value(view_keys::viewportKey).toObject());
}

QPointF CanvasWidget::world(QPointF screenPoint) const
{
    return (screenPoint - translation()) / scale();
}

/// @brief A status color for almost white and for dark cards, so that it remains visible in both themes.
struct StatusColor
{
    const char* light;
    const char* dark;
};

static constexpr StatusColor statusFailed{"#641908", "#f08e78"};
static constexpr StatusColor statusSkipped{"#87929a", "#73818b"};
static constexpr StatusColor statusDone{"#14804a", "#85d5ae"};

// How bright a color looks, from 0 to 1, as the contrast rules of the web (WCAG) measure it.
static double luminance(const QColor& color)
{
    const auto linear{[](double channel)
                      { return channel <= .04045 ? channel / 12.92 : std::pow((channel + .055) / 1.055, 2.4); }};
    return .2126 * linear(color.redF()) + .7152 * linear(color.greenF()) + .0722 * linear(color.blueF());
}

static StatusColor statusColor(const QString& text)
{
    using detail::StepStatus;
    if (const std::optional<StepStatus> status{detail::statusFromText(text)})
        switch (*status)
        {
        case StepStatus::Waiting:
        case StepStatus::Ready:
        case StepStatus::Running:
        case StepStatus::Reused:
        case StepStatus::Complete:
            return statusDone;
        case StepStatus::Failed:
            return statusFailed;
        case StepStatus::Skipped:
        case StepStatus::Cancelled:
            return statusSkipped;
        }
    return statusDone; // a text this version does not know
}

static QColor stateColor(const QString& status, const QColor& card)
{
    const StatusColor color{statusColor(status)};
    if (qGray(card.rgb()) < 128)
        return color.dark;
    // On a card that is not almost white, the color gets darker until its contrast to the card is 3 to 1.
    QColor line{color.light};
    while (luminance(card) + .05 < 3 * (luminance(line) + .05))
        line = line.darker(105);
    return line;
}

static QFont fitCardFont(QFont font, const QPaintDevice* device, double rowHeight)
{
    const int height{QFontMetrics(font, device).height()};
    if (height <= rowHeight)
        return font;
    const qreal factor{rowHeight / height};
    if (font.pixelSize() > 0)
        font.setPixelSize(qMax(1, qFloor(font.pixelSize() * factor)));
    else
        font.setPointSizeF(qMax(1., font.pointSizeF() * factor));
    return font;
}

static void curve(QPainter& painter, QPointF from, QPointF to, QColor color)
{
    double bend{qMax(34., std::abs(from.x() - to.x()) * .44)};
    QPainterPath path(from);
    path.cubicTo(from + QPointF(bend, 0), to - QPointF(bend, 0), to);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(color, 2));
    painter.drawPath(path);
}

void CanvasWidget::resizeEvent(QResizeEvent*)
{
    if (viewTools)
    {
        viewTools->adjustSize();
        viewTools->move(width() - viewTools->width() - metrics::sectionSpacing,
                        height() - viewTools->height() - metrics::sectionSpacing);
    }
}

bool CanvasWidget::event(QEvent* event)
{
    if (event->type() == QEvent::FocusOut)
    {
        gesture = {};
        focusPart({});
    }
    // A popup or a window switch during a drag takes the mouse, so its release never arrives here. Cancel
    // the drag as Escape does, so a wire being dragged does not stay armed for a later click.
    if (event->type() == QEvent::UngrabMouse && gesture.button != Qt::NoButton)
    {
        gesture = {};
        update();
    }
    if (event->type() == QEvent::KeyPress)
    {
        auto key{static_cast<QKeyEvent*>(event)->key()};
        if (key == Qt::Key_Tab || key == Qt::Key_Backtab)
        {
            const QList<Object> parts{scene.keyboardParts()};
            const qsizetype next{parts.indexOf(focusedPart) + (key == Qt::Key_Tab ? 1 : -1)};
            if (next >= 0 && next < parts.size())
            {
                focusPart(parts[next]);
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
                // Qt does not tell a screen reader on Windows that the description changed.
                QAccessibleAnnouncementEvent announcement{this, accessibleDescription()};
                QAccessible::updateAccessibility(&announcement);
#endif
                return true;
            }
        }
        if ((key == Qt::Key_Space || key == Qt::Key_Return || key == Qt::Key_Enter) && !focusedPart.isEmpty())
        {
            Object part{focusedPart};
            bool out{part.take("output").toBool()};
            if (!part.contains("port"))
                selectNode(part["node"].toString());
            else if (out)
            {
                gesture = {};
                gesture.phase = Phase::Armed;
                gesture.source = part;
                update();
                const std::function<void(QString)> report{message};
                report("Choose a compatible input.");
            }
            else if (gesture.phase == Phase::Armed)
                connectTo(std::move(part));
            return true;
        }
    }
    return QWidget::event(event);
}

void CanvasWidget::resetInteraction()
{
    ++documentRevision;
    wheelDistance = 0;
    gesture = {};
    focusPart({});
}

void CanvasWidget::focusPart(Object part)
{
    focusedPart = std::move(part);
    update();
    describeFocus();
}

// The canvas paints its cards and ports, so a screen reader only finds the focused one in this description.
void CanvasWidget::describeFocus()
{
    const auto id{focusedPart.value("node").toString()};
    const CanvasScene::Card* card{scene.find(id)};
    QString title{card ? card->title : QString{}};
    const auto sameTitle{[&](const CanvasScene::Card& other) { return other.title == title; }};
    if (std::count_if(scene.cards().begin(), scene.cards().end(), sameTitle) > 1)
        title += " (" + id + ")"; // as in the list of tools
    QStringList words;
    if (card && focusedPart.contains("port"))
        words = {(focusedPart.value("output").toBool() ? "Output: " : "Input: ") + focusedPart.value("port").toString(),
                 title};
    else if (card)
        words = {title, card->subtitle, reports.value(id).toObject().value("status").toString()};
    words.removeAll(QString{});
    const QString text{words.join(", ")};
    if (text != accessibleDescription())
        setAccessibleDescription(text);
}

void CanvasWidget::setWorkspace(Object nextWorkspace, bool documentChanged)
{
    workspace = std::move(nextWorkspace);
    scene.update(workspace);
    if (documentChanged)
    {
        gesture = {};
        if (!focusedPart.isEmpty() && !scene.keyboardParts().contains(focusedPart))
            focusedPart = {};
    }
    update();
    describeFocus();
}

void CanvasWidget::setReports(Object nextReports)
{
    reports = std::move(nextReports);
    update();
    describeFocus();
}

void CanvasWidget::setViewTools(QWidget* controls)
{
    viewTools = controls;
}

void CanvasWidget::paintEvent(QPaintEvent*)
{
    QPainter painter{this};
    const QPalette& colors{palette()};
    const QColor canvasText{colors.color(QPalette::WindowText)};
    const QColor accent{colors.color(QPalette::Highlight)};
    painter.fillRect(rect(), colors.brush(QPalette::Window));
    painter.setRenderHint(QPainter::Antialiasing);
    paintGrid(painter, canvasText);
    // Draw the graph in world coordinates after the viewport grid.
    painter.translate(translation());
    painter.scale(scale(), scale());
    if (gesture.phase == Phase::Move)
        scene.move(gesture.moving, gesture.offset);
    paintWires(painter, accent, canvasText);
    paintCards(painter, colors, accent);
    paintFocus(painter, canvasText);
    if (gesture.phase == Phase::Move)
        scene.move(gesture.moving, point(workspace_view::positions(workspace).value(gesture.moving).toObject()));
}

void CanvasWidget::paintGrid(QPainter& painter, const QColor& text) const
{
    double spacing{20 * scale()};
    QColor grid{text};
    grid.setAlphaF(.35f);
    painter.setPen(grid);
    for (double x{std::fmod(translation().x(), spacing)}; x < width(); x += spacing)
        for (double y{std::fmod(translation().y(), spacing)}; y < height(); y += spacing)
            painter.drawPoint(QPointF(x, y));
}

void CanvasWidget::paintWires(QPainter& painter, const QColor& accent, const QColor& text) const
{
    const QString selected{workspace_view::selection(workspace)};
    for (const CanvasScene::Wire& sceneWire : scene.wires())
        curve(painter, sceneWire.from, sceneWire.to,
              sceneWire.source == selected || sceneWire.target == selected ? accent : text);
    if (gesture.phase == Phase::Wire)
        curve(painter, scene.anchor(gesture.source, true), world(gesture.last), accent);
}

void CanvasWidget::paintCards(QPainter& painter, const QPalette& colors, const QColor& accent) const
{
    const QString selected{workspace_view::selection(workspace)};
    const QFont cardFont{fitCardFont(font(), this, card::subtitleRowHeight)};
    QFont titleFont{font()};
    titleFont.setWeight(qMax(titleFont.weight(), QFont::DemiBold));
    titleFont = fitCardFont(titleFont, this, card::titleRowHeight);
    const QFontMetrics titleMetrics{titleFont, this};
    const QFontMetrics cardMetrics{cardFont, this};
    const int textWidth{int(card::textWidth)};
    const QRectF titleRow{card::textInset, 4, card::textWidth, card::titleRowHeight};
    const QRectF subtitleRow{card::textInset, titleRow.bottom(), card::textWidth, card::subtitleRowHeight};
    const double headerLine{card::headerHeight - 1};
    const QColor cardText{colors.color(QPalette::Text)};
    QColor outline{cardText};
    outline.setAlphaF(.55f);
    for (const CanvasScene::Card& sceneCard : scene.cards())
    {
        const QString& id{sceneCard.id};
        painter.save();
        painter.translate(sceneCard.position);
        const QRectF box{QPointF{}, sceneCard.size};
        const bool selectedCard{id == selected};
        painter.setPen(QPen(selectedCard ? accent : outline, selectedCard ? 2 : 1));
        painter.setBrush(colors.brush(QPalette::Base));
        painter.drawRoundedRect(box, 4, 4);
        painter.fillRect(box.adjusted(1.5, 1.5, -1.5, headerLine - box.height()),
                         colors.brush(selectedCard ? QPalette::Highlight : QPalette::Button));
        painter.setPen(colors.color(selectedCard ? QPalette::HighlightedText : QPalette::ButtonText));
        painter.setFont(titleFont);
        painter.drawText(titleRow, Qt::AlignVCenter,
                         titleMetrics.elidedText(sceneCard.title, Qt::ElideRight, textWidth));
        painter.setFont(cardFont);
        painter.drawText(subtitleRow, Qt::AlignVCenter,
                         cardMetrics.elidedText(sceneCard.subtitle, Qt::ElideRight, textWidth));
        painter.setPen(outline);
        painter.drawLine(QPointF(0, headerLine), QPointF(card::width, headerLine));
        for (bool out : {false, true})
        {
            const QStringList& names{sceneCard.ports(out)};
            const QStringList& others{sceneCard.ports(!out)};
            for (int i{0}; i < names.size(); ++i)
            {
                Object portEndpoint{endpoint(id, names[i])};
                const QPointF pt{card::portOffset(i, out)};
                const int otherWidth{i < others.size() ? cardMetrics.horizontalAdvance(others[i]) : 0};
                const int room{int(card::portNameWidth(otherWidth))};
                painter.setPen(cardText);
                painter.drawText(QRectF(card::textInset, pt.y() - 10, card::textWidth, 20),
                                 (out ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter,
                                 cardMetrics.elidedText(names[i], Qt::ElideRight, room));
                painter.setBrush(accent);
                painter.setPen(Qt::NoPen);
                painter.drawEllipse(pt, 4, 4);
                if (out && detail::sameEndpoint(portEndpoint, gesture.source))
                {
                    painter.setBrush(colors.brush(QPalette::HighlightedText));
                    painter.drawEllipse(pt, 2, 2);
                }
            }
        }
        if (reports.contains(id))
        {
            const QString status{reports[id].toObject()["status"].toString()};
            painter.setPen(QPen(stateColor(status, colors.color(QPalette::Base)), 3));
            painter.drawLine(box.bottomLeft() + QPointF(3, -1), box.bottomRight() - QPointF(3, 1));
        }
        painter.restore();
    }
}

void CanvasWidget::paintFocus(QPainter& painter, const QColor& text) const
{
    if (hasFocus() && !focusedPart.isEmpty())
    {
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(text, 2, Qt::DashLine));
        if (focusedPart.contains("port"))
            painter.drawEllipse(scene.anchor(focusedPart, focusedPart["output"].toBool()), 8, 8);
        else
            painter.drawRect(
                QRectF(scene.position(focusedPart["node"].toString()), QSizeF(card::width, card::headerHeight)));
    }
}

void CanvasWidget::commitView(QPointF viewOffset, double zoomLevel)
{
    const std::function<void(QPointF, double)> commit{setView};
    commit(viewOffset, zoomLevel);
}

void CanvasWidget::selectNode(QString id)
{
    update();
    const std::function<void(QString)> choose{select};
    choose(std::move(id));
}

void CanvasWidget::connectTo(Object target)
{
    GestureState armed{std::exchange(gesture, {})};
    update();
    dispatchWire(std::move(armed.source), std::move(target), std::move(armed.previous));
}

void CanvasWidget::dispatchWire(Object from, Object target, Object previous)
{
    // The edit can synchronously close the workspace widget or load another document.
    const std::function<void(Object, Object, Object)> connectPorts{wire};
    connectPorts(std::move(from), std::move(target), std::move(previous));
}

void CanvasWidget::zoom(double factor, QPointF center)
{
    double zoomLevel{qBound(view_keys::minZoom, scale() * factor, view_keys::maxZoom)};
    QPointF viewOffset{center - world(center) * zoomLevel};
    if (gesture.phase == Phase::Pan)
    {
        gesture.origin = gesture.offset = viewOffset;
        gesture.start = gesture.last = center;
        gesture.panScale = zoomLevel;
        update();
        return;
    }
    commitView(viewOffset, zoomLevel);
}

void CanvasWidget::fit()
{
    const QRectF bounds{scene.bounds()};
    if (bounds.isEmpty())
        return;
    double zoomLevel{qBound(
        view_keys::minZoom,
        qMin((width() - view_keys::fitPadding) / bounds.width(), (height() - view_keys::fitPadding) / bounds.height()),
        view_keys::fitMaxZoom)};
    commitView(QPointF(width() / 2., height() / 2.) - bounds.center() * zoomLevel, zoomLevel);
}

void CanvasWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton && event->button() != Qt::MiddleButton)
        return;
    // One gesture at a time: another button pressed during a drag is ignored, so a wire being dragged
    // keeps its source and is resolved when its own button is released.
    if (gesture.button != Qt::NoButton && (event->buttons() & ~event->button()))
        return;
    focusPart({});
    const QPointer<CanvasWidget> alive{this};
    const quint64 revision{documentRevision};
    setFocus();
    if (!alive || revision != documentRevision)
        return;
    GestureState next;
    next.last = next.start = event->position();
    next.button = event->button();
    const QPointF graphPoint{world(next.start)};
    Object in{scene.portAt(graphPoint, false)};
    Object out{scene.portAt(graphPoint, true)};
    if (event->button() == Qt::LeftButton)
    {
        if (!out.isEmpty())
        {
            next.phase = Phase::Wire;
            next.source = std::move(out);
            gesture = std::move(next);
            update();
            return;
        }
        if (!in.isEmpty())
        {
            if (gesture.phase == Phase::Armed)
            {
                connectTo(std::move(in));
                return;
            }
            for (const QJsonValue& edgeValue : workspace.value("graph").toObject()["edges"].toArray())
            {
                auto edge{edgeValue.toObject()};
                auto to{edge["to"].toObject()};
                if (detail::sameEndpoint(to, in))
                {
                    next.phase = Phase::Wire;
                    next.source = edge["from"].toObject();
                    next.previous = std::move(to);
                    gesture = std::move(next);
                    return;
                }
            }
            selectNode(in["node"].toString());
            return;
        }
        next.moving = scene.cardAt(graphPoint);
        if (!next.moving.isEmpty())
        {
            next.origin = next.offset = scene.position(next.moving);
            next.phase = Phase::Move;
            gesture = std::move(next);
            selectNode(gesture.moving);
            return;
        }
    }
    next.origin = next.offset = translation();
    next.panScale = scale();
    next.phase = Phase::Pan;
    gesture = std::move(next);
}

void CanvasWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (gesture.phase != Phase::Move && gesture.phase != Phase::Pan && gesture.phase != Phase::Wire)
        return;
    gesture.last = event->position();
    if (gesture.phase == Phase::Move)
        gesture.offset = (gesture.origin + (gesture.last - gesture.start) / scale()).toPoint();
    if (gesture.phase == Phase::Pan)
        gesture.offset = gesture.origin + gesture.last - gesture.start;
    update();
}

void CanvasWidget::mouseReleaseEvent(QMouseEvent* event)
{
    if (gesture.button == Qt::NoButton || event->button() != gesture.button)
        return;
    mouseMoveEvent(event);
    GestureState finished{std::exchange(gesture, {})};
    update();
    if (finished.phase == Phase::Move)
    {
        if (finished.offset != finished.origin)
        {
            const std::function<void(QString, QPointF)> move{moveNode};
            move(std::move(finished.moving), finished.offset);
        }
        return;
    }
    if (finished.phase == Phase::Pan)
    {
        commitView(finished.offset, finished.panScale);
        return;
    }

    const QPointF cursor{world(finished.last)};
    const QPoint pixel{qFloor(finished.last.x()), qFloor(finished.last.y())};
    const bool onCanvas{rect().contains(pixel) && !childAt(pixel)};
    Object target{onCanvas ? scene.portAt(cursor, false) : Object{}};
    const bool dragged{(finished.last - finished.start).manhattanLength() > 5};
    // Only a click on an output may leave a source armed for the next input click.
    if (target.isEmpty() && !dragged && finished.previous.isEmpty() && onCanvas)
    {
        gesture.phase = Phase::Armed;
        gesture.source = std::move(finished.source);
        return;
    }
    if (!target.isEmpty() && !detail::sameEndpoint(target, finished.previous))
    {
        dispatchWire(std::move(finished.source), std::move(target), std::move(finished.previous));
        return;
    }
    if (!target.isEmpty() || !dragged)
        return;
    if (!finished.previous.isEmpty() && onCanvas && scene.cardAt(cursor).isEmpty() &&
        scene.portAt(cursor, true).isEmpty())
        dispatchWire({}, std::move(finished.previous), {});
    else
    {
        const std::function<void(QString)> report{message};
        report("Drop on a compatible input port.");
    }
}

void CanvasWidget::wheelEvent(QWheelEvent* event)
{
    event->accept();
    wheelDistance += event->angleDelta().y();
    // Wait for a meaningful view change before saving another recovery snapshot.
    if (qAbs(wheelDistance) >= 30)
    {
        const qint64 distance{std::exchange(wheelDistance, 0)};
        zoom(std::pow(view_keys::wheelZoom, distance / 120.0), event->position());
    }
}

void CanvasWidget::keyPressEvent(QKeyEvent* event)
{
    QPointF delta;
    switch (event->key())
    {
    case Qt::Key_Left:
        delta = {45, 0};
        break;
    case Qt::Key_Right:
        delta = {-45, 0};
        break;
    case Qt::Key_Up:
        delta = {0, 45};
        break;
    case Qt::Key_Down:
        delta = {0, -45};
        break;
    case Qt::Key_Escape:
        gesture = {};
        update();
        return;
    case Qt::Key_Delete:
        if (!event->isAutoRepeat())
        {
            const std::function<void(QString)> erase{remove};
            erase(workspace_view::selection(workspace));
        }
        return;
    default:
        QWidget::keyPressEvent(event);
        return;
    }
    if (gesture.phase == Phase::Pan)
    {
        gesture.origin += delta;
        gesture.offset += delta;
    }
    auto retained{workspace.value(view_keys::viewportKey).toObject()};
    commitView(point(retained) + delta, retained["scale"].toDouble());
}

/// @brief The entries of a node's context menu. The menu of a free spot has only steps to add.
struct CanvasWidget::MenuEntries
{
    QHash<QAction*, ViewerPort> ports;
    QAction* remove{nullptr};
};

// Fills the menu for the node with this ID, or for a free spot when the ID is empty.
CanvasWidget::MenuEntries CanvasWidget::fillContextMenu(QMenu& menu, const QString& id) const
{
    MenuEntries entries;
    if (id.isEmpty())
    {
        for (const Step& step : registry.steps())
            menu.addAction(step.title)->setData(ref(step.id, step.version));
        return entries;
    }
    const Object graph{workspace.value("graph").toObject()};
    if (viewPort)
    {
        const Step step{stepOf(registry, findNode(graph, id)).value_or(Step{})};
        const QStringList outputs{portNames(step.outputs)};
        const QStringList inputs{portNames(step.inputs)};
        if (!outputs.isEmpty() || !inputs.isEmpty())
        {
            QMenu* portMenu{menu.addMenu("View port")};
            portMenu->setObjectName("viewPortMenu");
            const auto addPorts{[&](const QStringList& names, bool output)
                                {
                                    if (names.isEmpty())
                                        return;
                                    QMenu* group{portMenu->addMenu(output ? "Outputs" : "Inputs")};
                                    group->setObjectName(output ? "viewOutputPorts" : "viewInputPorts");
                                    for (const QString& name : names)
                                    {
                                        QString label{name};
                                        label.replace("&", "&&");
                                        const ViewerPort port{name, output};
                                        QAction* action{group->addAction(label)};
                                        if (isViewingPort)
                                        {
                                            action->setCheckable(true);
                                            action->setChecked(isViewingPort(id, port));
                                        }
                                        entries.ports.insert(action, port);
                                    }
                                }};
            addPorts(outputs, true);
            addPorts(inputs, false);
            menu.addSeparator();
        }
    }
    entries.remove = menu.addAction("Remove node");
    entries.remove->setEnabled(graph["nodes"].toArray().size() > 1);
    return entries;
}

void CanvasWidget::contextMenuEvent(QContextMenuEvent* event)
{
    const bool keyboard{event->reason() == QContextMenuEvent::Keyboard};
    const QPoint local{keyboard ? rect().center() : event->pos()};
    const QPointF pt{world(local)};
    const Object graph{workspace.value("graph").toObject()};
    QString target{scene.cardAt(pt)};
    const QString selected{workspace_view::selection(workspace)};
    if (keyboard && !selected.isEmpty())
        target = selected;
    const QPointer<QMenu> menu{new QMenu(this)};
    const MenuEntries entries{fillContextMenu(*menu, target)};
    const quint64 revision{documentRevision};
    QAction* action{menu->exec(mapToGlobal(local))};
    // The host can delete the workspace widget or load another document while the menu is open.
    if (!menu)
        return;
    menu->deleteLater();
    if (!action || revision != documentRevision || graph != workspace.value("graph").toObject())
        return;
    if (const auto viewed{entries.ports.constFind(action)}; viewed != entries.ports.constEnd())
        viewNodePort(target, viewed.value());
    else if (action == entries.remove)
    {
        const std::function<void(QString)> erase{remove};
        erase(target);
    }
    else if (target.isEmpty())
    {
        const std::function<void(Object, QPointF)> insert{add};
        insert(action->data().toJsonObject(), pt);
    }
}

void CanvasWidget::viewNodePort(const QString& id, const ViewerPort& port)
{
    // The host can delete the workspace widget or load another document when the selection changes.
    const std::function<void(const ViewerPort&)> show{viewPort};
    const QPointer<CanvasWidget> alive{this};
    const quint64 revision{documentRevision};
    const Object graph{workspace.value("graph").toObject()};
    selectNode(id);
    if (alive && revision == documentRevision && workspace.value("graph").toObject() == graph &&
        workspace_view::selection(workspace) == id)
        show(port);
}
} // namespace smartflow
