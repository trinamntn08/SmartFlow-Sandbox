#include "canvasWidget.h"
#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <smartflow/validation.h>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>
#include <cmath>

namespace smartflow
{
static QPointF point(Object value)
{
    return {value["x"].toDouble(), value["y"].toDouble()};
}

static bool samePort(const Object& first, const Object& second)
{
    return first["node"] == second["node"] && first["port"] == second["port"];
}

CanvasWidget::CanvasWidget(const Registry& sourceRegistry, const Object& initialWorkspace, QWidget* parent)
    : QWidget(parent), registry(sourceRegistry), workspace(initialWorkspace)
{
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName("Graph canvas");
    setObjectName("canvas");
    setMouseTracking(true);
}

double CanvasWidget::scale() const
{
    return gesture == Pan ? panScale : workspace["viewport"].toObject()["scale"].toDouble(.75);
}

QPointF CanvasWidget::translation() const
{
    return gesture == Pan ? offset : point(workspace["viewport"].toObject());
}

QPointF CanvasWidget::world(QPointF screenPoint) const
{
    return (screenPoint - translation()) / scale();
}

QPointF CanvasWidget::position(QString id) const
{
    return gesture == Move && id == moving ? offset : point(workspace["positions"].toObject()[id].toObject());
}

QStringList CanvasWidget::ports(Object node, bool output) const
{
    // A registered step or a component instance: one port per declared input and output, by name.
    const Object contract{contractOf(registry, node)};
    if (!contract.isEmpty())
        return (output ? outputsOf(contract) : contract["inputs"].toObject()).keys();
    QStringList names;
    for (const QJsonValue& edgeValue : workspace["graph"].toObject()["edges"].toArray())
    {
        auto connection{edgeValue.toObject()[output ? "from" : "to"].toObject()};
        if (connection["node"] == node["id"])
            names << connection["port"].toString();
    }
    names.removeDuplicates();
    return names;
}

QSizeF CanvasWidget::extent(Object node) const
{
    return {188, 58. + 21 * std::max({qsizetype(1), ports(node, false).size(), ports(node, true).size()})};
}

// The line under a card: failures stand out, a skipped step is muted, every other state is as before.
static QColor stateColor(QString status)
{
    if (status == "failed")
        return "#f08e78";
    if (status == "skipped")
        return "#73818b";
    return "#85d5ae"; // waiting, ready, running, reused, complete, cancelled
}

QPointF CanvasWidget::anchor(Object portEndpoint, bool output) const
{
    Object node{findNode(workspace["graph"].toObject(), portEndpoint["node"].toString())};
    qsizetype portIndex{ports(node, output).indexOf(portEndpoint["port"].toString())};
    return position(portEndpoint["node"].toString()) +
           QPointF(output ? 188 : 0, 48 + 21 * (qMax(0, int(portIndex)) + .5));
}

Object CanvasWidget::hitPort(QPointF graphPoint, bool out) const
{
    for (const QJsonValue& nodeValue : workspace["graph"].toObject()["nodes"].toArray())
    {
        auto node{nodeValue.toObject()};
        for (const QString& name : ports(node, out))
        {
            Object portEndpoint{endpoint(node["id"].toString(), name)};
            QPointF portAnchor{anchor(portEndpoint, out)};
            if (QRectF(portAnchor + QPointF(out ? -47 : -7, -10), QSizeF(54, 21)).contains(graphPoint))
                return portEndpoint;
        }
    }
    return {};
}

QString CanvasWidget::hitNode(QPointF graphPoint) const
{
    auto nodes{workspace["graph"].toObject()["nodes"].toArray()};
    for (qsizetype i{nodes.size()}; i > 0; --i)
    {
        auto node{nodes[i - 1].toObject()};
        QString id{node["id"].toString()};
        if (QRectF(position(id), extent(node)).contains(graphPoint))
            return id;
    }
    return {};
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

QList<Object> CanvasWidget::keyboardParts() const
{
    QList<Object> parts;
    for (const QJsonValue& val : workspace.value("graph").toObject().value("nodes").toArray())
    {
        auto node{val.toObject()};
        auto id{node.value("id").toString()};
        parts.append(Object{{"node", id}});
        for (bool out : {false, true})
            for (const QString& name : ports(node, out))
            {
                Object portEndpoint{endpoint(id, name)};
                portEndpoint["output"] = out;
                parts.append(portEndpoint);
            }
    }
    return parts;
}

bool CanvasWidget::event(QEvent* event)
{
    if (event->type() == QEvent::FocusOut)
    {
        focusedPart = -1;
        update();
    }
    // A popup or a window switch during a drag takes the mouse, so its release never arrives here. Cancel
    // the drag as Escape does, so a wire being dragged does not stay armed for a later click.
    if ((event->type() == QEvent::FocusOut || event->type() == QEvent::UngrabMouse) && gesture != Idle)
    {
        gesture = Idle;
        source = previous = {};
        update();
    }
    if (event->type() == QEvent::KeyPress)
    {
        auto key{static_cast<QKeyEvent*>(event)->key()};
        QList<Object> parts{keyboardParts()};
        if (key == Qt::Key_Tab || key == Qt::Key_Backtab)
        {
            const int next{focusedPart + (key == Qt::Key_Tab ? 1 : -1)};
            if (next >= 0 && next < parts.size())
            {
                focusedPart = next;
                update();
                return true;
            }
        }
        if ((key == Qt::Key_Space || key == Qt::Key_Return) && focusedPart >= 0 && focusedPart < parts.size())
        {
            Object part{parts[focusedPart]};
            bool out{part.take("output").toBool()};
            if (!part.contains("port"))
                select(part["node"].toString());
            else if (out)
            {
                source = part;
                previous = {};
                message("Choose a compatible input.");
            }
            else if (!source.isEmpty())
            {
                wire(source, part, previous);
                source = previous = {};
            }
            update();
            return true;
        }
    }
    return QWidget::event(event);
}

void CanvasWidget::paintEvent(QPaintEvent*)
{
    QPainter painter{this};
    painter.fillRect(rect(), QColor("#101b24"));
    painter.setRenderHint(QPainter::Antialiasing);
    double spacing{20 * scale()};
    painter.setPen(QColor("#34434e"));
    for (double x{std::fmod(translation().x(), spacing)}; x < width(); x += spacing)
        for (double y{std::fmod(translation().y(), spacing)}; y < height(); y += spacing)
            painter.drawPoint(QPointF(x, y));
    // Draw connections and nodes in graph coordinates after the viewport grid.
    painter.translate(translation());
    painter.scale(scale(), scale());
    auto graph{workspace["graph"].toObject()};
    QJsonValue selected{workspace["selection"]};
    for (const QJsonValue& value : graph["edges"].toArray())
    {
        auto edge{value.toObject()};
        auto sourceEndpoint{edge["from"].toObject()};
        auto targetEndpoint{edge["to"].toObject()};
        curve(painter, anchor(sourceEndpoint, true), anchor(targetEndpoint, false),
              sourceEndpoint["node"] == selected || targetEndpoint["node"] == selected ? "#8be1e6" : "#687f8c");
    }
    if (gesture == Wire && !source.isEmpty())
        curve(painter, anchor(source, true), world(last), "#a3edf1");
    for (const QJsonValue& value : graph["nodes"].toArray())
    {
        const auto node{value.toObject()};
        QString id{node["id"].toString()};
        // The card names the step and its algorithm, or the component and that it is one. A step this
        // registry does not know keeps the IDs it was saved with.
        const Object contract{contractOf(registry, node)};
        const Object algorithm{algorithmOf(registry, node)};
        auto title{contract["title"].toString()};
        auto subtitle{algorithm["title"].toString()};
        if (title.isEmpty())
            title = isInstance(node) ? node["component"].toObject().value("title").toString("Component")
                                     : node["contract"].toObject().value("id").toString();
        if (subtitle.isEmpty())
            subtitle = isInstance(node) ? QString("Component") : node["algorithm"].toObject().value("id").toString();
        QStringList ins{ports(node, false)};
        QStringList outs{ports(node, true)};
        painter.save();
        painter.translate(position(id));
        QRectF box{QPointF(), extent(node)};
        painter.setPen(QPen(QColor(id == selected ? "#8be1e6" : "#455664"), id == selected ? 2 : 1));
        painter.setBrush(QColor("#172631"));
        painter.drawRoundedRect(box, 4, 4);
        painter.fillRect(box.adjusted(1.5, 1.5, -1.5, 47 - box.height()),
                         QColor(id == selected ? "#274c56" : "#243a47"));
        QFont font{painter.font()};
        font.setPixelSize(14);
        font.setBold(true);
        painter.setFont(font);
        painter.setPen(QColor("#edf3f7"));
        painter.drawText(QRectF(10, 4, 168, 21), Qt::AlignVCenter,
                         painter.fontMetrics().elidedText(title, Qt::ElideRight, 168));
        font.setPixelSize(12);
        font.setBold(false);
        painter.setFont(font);
        painter.setPen(QColor("#adbec9"));
        painter.drawText(QRectF(10, 25, 168, 18), Qt::AlignLeft, subtitle);
        painter.drawLine(QPointF(0, 47), QPointF(188, 47));
        for (bool out : {false, true})
        {
            QStringList names{out ? outs : ins};
            for (int i{0}; i < names.size(); ++i)
            {
                Object portEndpoint{endpoint(id, names[i])};
                QPointF pt{anchor(portEndpoint, out) - position(id)};
                painter.setPen(QColor("#dce8ee"));
                painter.drawText(QRectF(10, pt.y() - 10, 168, 20),
                                 (out ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter, names[i]);
                painter.setBrush(portEndpoint == source ? QColor("#ffffff") : QColor("#8be1e6"));
                painter.setPen(Qt::NoPen);
                painter.drawEllipse(pt, 4, 4);
            }
        }
        if (reports.contains(id))
        {
            painter.setPen(QPen(stateColor(reports[id].toObject()["status"].toString()), 3));
            painter.drawLine(box.bottomLeft() + QPointF(3, -1), box.bottomRight() - QPointF(3, 1));
        }
        painter.restore();
    }
    if (hasFocus() && focusedPart >= 0)
    {
        QList<Object> parts{keyboardParts()};
        if (focusedPart < parts.size())
        {
            Object part{parts[focusedPart]};
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(QColor("#ddfbff"), 2, Qt::DashLine));
            if (part.contains("port"))
                painter.drawEllipse(anchor(part, part["output"].toBool()), 8, 8);
            else
                painter.drawRect(QRectF(position(part["node"].toString()), QSizeF(188, 48)));
        }
    }
}

void CanvasWidget::commitView(QPointF viewOffset, double zoomLevel)
{
    setView({{"x", viewOffset.x()}, {"y", viewOffset.y()}, {"scale", zoomLevel}});
}

void CanvasWidget::zoom(double factor, QPointF center)
{
    double zoomLevel{qBound(.25, scale() * factor, 2.)};
    QPointF viewOffset{center - world(center) * zoomLevel};
    if (gesture == Pan)
    {
        origin = offset = viewOffset;
        start = last = center;
        panScale = zoomLevel;
        update();
        return;
    }
    commitView(viewOffset, zoomLevel);
}

void CanvasWidget::fit()
{
    QRectF bounds;
    for (const QJsonValue& nodeValue : workspace["graph"].toObject()["nodes"].toArray())
    {
        auto node{nodeValue.toObject()};
        bounds |= QRectF(position(node["id"].toString()), extent(node));
    }
    if (bounds.isEmpty())
        return;
    double zoomLevel{qBound(.25, qMin((width() - 42) / bounds.width(), (height() - 42) / bounds.height()), 1.25)};
    commitView(QPointF(width() / 2., height() / 2.) - bounds.center() * zoomLevel, zoomLevel);
}

void CanvasWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton && event->button() != Qt::MiddleButton)
        return;
    // One gesture at a time: another button pressed during a drag is ignored, so a wire being dragged
    // keeps its source and is resolved when its own button is released.
    if (gesture != Idle && (event->buttons() & ~event->button()))
        return;
    focusedPart = -1;
    setFocus();
    last = start = event->position();
    gestureButton = event->button();
    QPointF graphPoint{world(start)};
    Object in{hitPort(graphPoint, false)};
    Object out{hitPort(graphPoint, true)};
    if (event->button() == Qt::LeftButton)
    {
        if (!out.isEmpty())
        {
            source = out;
            previous = {};
            gesture = Wire;
            update();
            return;
        }
        if (!in.isEmpty())
        {
            if (!source.isEmpty())
            {
                wire(source, in, previous);
                source = previous = {};
                update();
                return;
            }
            for (const QJsonValue& edgeValue : workspace["graph"].toObject()["edges"].toArray())
            {
                auto edge{edgeValue.toObject()};
                auto to{edge["to"].toObject()};
                if (samePort(to, in))
                {
                    source = edge["from"].toObject();
                    previous = to; // Keep any saved endpoint fields for the edit callback.
                    gesture = Wire;
                    return;
                }
            }
            select(in["node"].toString());
            return;
        }
        moving = hitNode(graphPoint);
        if (!moving.isEmpty())
        {
            origin = offset = position(moving);
            gesture = Move;
            select(moving);
            return;
        }
    }
    origin = offset = translation();
    panScale = scale();
    gesture = Pan;
}

void CanvasWidget::mouseMoveEvent(QMouseEvent* event)
{
    last = event->position();
    if (gesture == Move)
        offset = (origin + (last - start) / scale()).toPoint();
    if (gesture == Pan)
        offset = origin + last - start;
    update();
}

void CanvasWidget::mouseReleaseEvent(QMouseEvent* event)
{
    if (gesture == Idle || event->button() != gestureButton)
        return;
    mouseMoveEvent(event);
    Gesture old{gesture};
    gesture = Idle;
    if (old == Move && offset != origin)
        moveNode(moving, offset);
    if (old == Pan)
        commitView(offset, panScale);
    if (old == Wire)
    {
        const QPointF cursor{world(last)};
        const QPoint pixel{qFloor(last.x()), qFloor(last.y())};
        const bool onCanvas{rect().contains(pixel) && !childAt(pixel)};
        const Object dst{onCanvas ? hitPort(cursor, false) : Object{}};
        const bool dragged{(last - start).manhattanLength() > 5};
        if (!dst.isEmpty())
        {
            if (!samePort(dst, previous))
                wire(source, dst, previous);
        }
        else if (dragged)
        {
            if (!previous.isEmpty() && onCanvas && hitNode(cursor).isEmpty() && hitPort(cursor, true).isEmpty())
                wire({}, previous, {});
            else
                message("Drop on a compatible input port.");
        }
        // Only a click on an output may leave a source armed for the next input click.
        if (!dst.isEmpty() || dragged || !previous.isEmpty() || !onCanvas)
            source = previous = {};
    }
    update();
}

void CanvasWidget::wheelEvent(QWheelEvent* event)
{
    zoom(event->angleDelta().y() > 0 ? 1.12 : 1 / 1.12, event->position());
    event->accept();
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
        gesture = Idle;
        source = previous = {};
        update();
        return;
    case Qt::Key_Delete:
        if (!event->isAutoRepeat())
            remove(workspace["selection"].toString());
        return;
    default:
        QWidget::keyPressEvent(event);
        return;
    }
    if (gesture == Pan)
    {
        origin += delta;
        offset += delta;
    }
    auto retained{workspace["viewport"].toObject()};
    commitView(point(retained) + delta, retained["scale"].toDouble());
}

void CanvasWidget::contextMenuEvent(QContextMenuEvent* event)
{
    QPoint local{event->reason() == QContextMenuEvent::Keyboard ? rect().center() : event->pos()};
    QPointF pt{world(local)};
    QMenu menu{this};
    for (const Step& step : registry.steps())
    {
        Object descriptor{step.descriptor};
        menu.addAction(descriptor["title"].toString(), [=] { add(descriptor, pt); });
    }
    QString target{hitNode(pt)};
    if (!target.isEmpty())
    {
        menu.addSeparator();
        menu.addAction("Remove node", [=] { remove(target); })
            ->setEnabled(workspace["graph"].toObject()["nodes"].toArray().size() > 1);
    }
    menu.exec(mapToGlobal(local));
}
} // namespace smartflow
