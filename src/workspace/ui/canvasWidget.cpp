#include "canvasWidget.h"
#include "../../flow/persistence/projectView.h"
#include "../../flow/graphTypes.h"
#include "../cardGeometry.h"
#include "workspaceViewer.h"
#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <smartflow/validation.h>
#include <QFontMetrics>
#include <QHash>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QtMath>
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

// Pick execution colors for the card surface so they remain visible in light and dark themes.
static QColor stateColor(const QString& status, bool lightCard)
{
    if (status == "failed")
        return lightCard ? "#641908" : "#f08e78";
    if (status == "skipped")
        return lightCard ? "#2b3338" : "#73818b";
    return lightCard ? "#103a27" : "#85d5ae"; // waiting, ready, running, reused, complete, cancelled
}

static QFont fitCardFont(QFont font, const QPaintDevice* device, int rowHeight)
{
    const int height{QFontMetrics(font, device).height()};
    if (height <= rowHeight)
        return font;
    const qreal factor{qreal(rowHeight) / height};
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
        viewTools->move(width() - viewTools->width() - 8, height() - viewTools->height() - 8);
    }
}

bool CanvasWidget::event(QEvent* event)
{
    if (event->type() == QEvent::FocusOut)
    {
        focusedPart = {};
        gesture = {};
        update();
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
                focusedPart = parts[next];
                update();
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
    focusedPart = {};
    update();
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
        scene.move(gesture.moving,
                   point(workspace.value(view_keys::positionsKey).toObject().value(gesture.moving).toObject()));
}

void CanvasWidget::paintGrid(QPainter& painter, const QColor& text) const
{
    double spacing{20 * scale()};
    QColor grid{text};
    grid.setAlphaF(.35);
    painter.setPen(grid);
    for (double x{std::fmod(translation().x(), spacing)}; x < width(); x += spacing)
        for (double y{std::fmod(translation().y(), spacing)}; y < height(); y += spacing)
            painter.drawPoint(QPointF(x, y));
}

void CanvasWidget::paintWires(QPainter& painter, const QColor& accent, const QColor& text) const
{
    const QString selected{workspace.value(view_keys::selectionKey).toString()};
    for (const CanvasScene::Wire& wire : scene.wires())
        curve(painter, wire.from, wire.to, wire.source == selected || wire.target == selected ? accent : text);
    if (gesture.phase == Phase::Wire)
        curve(painter, scene.anchor(gesture.source, true), world(gesture.last), accent);
}

void CanvasWidget::paintCards(QPainter& painter, const QPalette& colors, const QColor& accent) const
{
    const QString selected{workspace.value(view_keys::selectionKey).toString()};
    const QFont cardFont{fitCardFont(font(), this, 18)};
    QFont titleFont{font()};
    titleFont.setWeight(qMax(titleFont.weight(), QFont::DemiBold));
    titleFont = fitCardFont(titleFont, this, 21);
    const QFontMetrics titleMetrics{titleFont, this};
    const QFontMetrics cardMetrics{cardFont, this};
    const QColor cardText{colors.color(QPalette::Text)};
    const bool lightCard{qGray(colors.color(QPalette::Base).rgb()) >= 128};
    QColor outline{cardText};
    outline.setAlphaF(.55);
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
        painter.fillRect(box.adjusted(1.5, 1.5, -1.5, 47 - box.height()),
                         colors.brush(selectedCard ? QPalette::Highlight : QPalette::Button));
        painter.setPen(colors.color(selectedCard ? QPalette::HighlightedText : QPalette::ButtonText));
        painter.setFont(titleFont);
        painter.drawText(QRectF(10, 4, 168, 21), Qt::AlignVCenter,
                         titleMetrics.elidedText(sceneCard.title, Qt::ElideRight, 168));
        painter.setFont(cardFont);
        painter.drawText(QRectF(10, 25, 168, 18), Qt::AlignVCenter,
                         cardMetrics.elidedText(sceneCard.subtitle, Qt::ElideRight, 168));
        painter.setPen(outline);
        painter.drawLine(QPointF(0, 47), QPointF(card::width, 47));
        for (bool out : {false, true})
        {
            const QStringList& names{sceneCard.ports(out)};
            for (int i{0}; i < names.size(); ++i)
            {
                Object portEndpoint{endpoint(id, names[i])};
                const QPointF pt{card::portOffset(i, out)};
                painter.setPen(cardText);
                painter.drawText(QRectF(10, pt.y() - 10, 168, 20),
                                 (out ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter,
                                 cardMetrics.elidedText(names[i], Qt::ElideRight, 168));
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
            painter.setPen(QPen(stateColor(reports[id].toObject()["status"].toString(), lightCard), 3));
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
    double zoomLevel{
        qBound(view_keys::minZoom, qMin((width() - 42) / bounds.width(), (height() - 42) / bounds.height()), 1.25)};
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
    focusedPart = {};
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
        zoom(std::pow(1.12, distance / 120.0), event->position());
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
            erase(workspace.value(view_keys::selectionKey).toString());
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

void CanvasWidget::contextMenuEvent(QContextMenuEvent* event)
{
    const bool keyboard{event->reason() == QContextMenuEvent::Keyboard};
    const QPoint local{keyboard ? rect().center() : event->pos()};
    const QPointF pt{world(local)};
    const Object graph{workspace.value("graph").toObject()};
    QString target{scene.cardAt(pt)};
    if (keyboard && !workspace.value(view_keys::selectionKey).toString().isEmpty())
        target = workspace.value(view_keys::selectionKey).toString();
    const QPointer<QMenu> menu{new QMenu(this)};
    QHash<QAction*, ViewerPort> portActions;
    if (viewPort && !target.isEmpty())
    {
        const Object stepType{stepTypeOf(registry, findNode(graph, target))};
        const QStringList outputs{outputsOf(stepType).keys()};
        const QStringList inputs{stepType.value("inputs").toObject().keys()};
        if (!outputs.isEmpty() || !inputs.isEmpty())
        {
            QMenu* portMenu{menu->addMenu("View port")};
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
                                            action->setChecked(isViewingPort(target, port));
                                        }
                                        portActions.insert(action, port);
                                    }
                                }};
            addPorts(outputs, true);
            addPorts(inputs, false);
        }
    }
    QAction* removeAction{nullptr};
    if (target.isEmpty())
    {
        for (const Step& step : registry.steps())
        {
            const Object& descriptor{step.descriptor};
            menu->addAction(descriptor["title"].toString())->setData(descriptor);
        }
    }
    else
    {
        if (!portActions.isEmpty())
            menu->addSeparator();
        removeAction = menu->addAction("Remove node");
        removeAction->setEnabled(graph["nodes"].toArray().size() > 1);
    }
    const quint64 revision{documentRevision};
    QAction* action{menu->exec(mapToGlobal(local))};
    if (!menu)
        return;
    menu->deleteLater();
    if (!action || revision != documentRevision || graph != workspace.value("graph").toObject())
        return;
    if (const auto viewed{portActions.constFind(action)}; viewed != portActions.constEnd())
    {
        const ViewerPort port{viewed.value()};
        const std::function<void(const ViewerPort&)> show{viewPort};
        const QPointer<CanvasWidget> alive{this};
        selectNode(target);
        if (alive && revision == documentRevision && workspace.value("graph").toObject() == graph &&
            workspace.value(view_keys::selectionKey).toString() == target)
            show(port);
        return;
    }
    if (action == removeAction)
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
} // namespace smartflow
