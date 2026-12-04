#include "canvas.h"
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>
#include <cmath>

namespace smartflow
{
static QPointF point(Object o)
{
    return {o["x"].toDouble(), o["y"].toDouble()};
}

static bool samePort(const Object& a, const Object& b)
{
    return a["node"] == b["node"] && a["port"] == b["port"];
}

Canvas::Canvas(const Registry& r, const Object& w, QWidget* p) : QWidget(p), registry(r), workspace(w)
{
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName("Graph canvas");
    setObjectName("canvas");
    setMouseTracking(true);
}

double Canvas::scale() const
{
    return gesture == Pan ? panScale : workspace["viewport"].toObject()["scale"].toDouble(.75);
}

QPointF Canvas::translation() const
{
    return gesture == Pan ? offset : point(workspace["viewport"].toObject());
}

QPointF Canvas::world(QPointF p) const
{
    return (p - translation()) / scale();
}

QPointF Canvas::position(QString id) const
{
    return gesture == Move && id == moving ? offset : point(workspace["positions"].toObject()[id].toObject());
}

QStringList Canvas::ports(Object node, bool output) const
{
    // A registered step or a component instance: one port per declared input and output, by name.
    const auto contract = contractOf(registry, node);
    if (!contract.isEmpty())
        return (output ? outputsOf(contract) : contract["inputs"].toObject()).keys();
    QStringList names;
    for (auto v : workspace["graph"].toObject()["edges"].toArray())
    {
        auto e = v.toObject()[output ? "from" : "to"].toObject();
        if (e["node"] == node["id"])
            names << e["port"].toString();
    }
    names.removeDuplicates();
    return names;
}

QSizeF Canvas::extent(Object node) const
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

QPointF Canvas::anchor(Object e, bool output) const
{
    auto n = findNode(workspace["graph"].toObject(), e["node"].toString());
    auto i = ports(n, output).indexOf(e["port"].toString());
    return position(e["node"].toString()) + QPointF(output ? 188 : 0, 48 + 21 * (qMax(0, int(i)) + .5));
}

Object Canvas::hitPort(QPointF p, bool out) const
{
    for (auto v : workspace["graph"].toObject()["nodes"].toArray())
    {
        auto n = v.toObject();
        for (auto name : ports(n, out))
        {
            auto e = endpoint(n["id"].toString(), name);
            auto a = anchor(e, out);
            if (QRectF(a + QPointF(out ? -47 : -7, -10), QSizeF(54, 21)).contains(p))
                return e;
        }
    }
    return {};
}

QString Canvas::hitNode(QPointF p) const
{
    auto nodes = workspace["graph"].toObject()["nodes"].toArray();
    for (auto i = nodes.size(); i > 0; --i)
    {
        auto n = nodes[i - 1].toObject();
        QString id = n["id"].toString();
        if (QRectF(position(id), extent(n)).contains(p))
            return id;
    }
    return {};
}

static void curve(QPainter& painter, QPointF a, QPointF b, QColor color)
{
    double bend = qMax(34., std::abs(a.x() - b.x()) * .44);
    QPainterPath path(a);
    path.cubicTo(a + QPointF(bend, 0), b - QPointF(bend, 0), b);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(color, 2));
    painter.drawPath(path);
}

void Canvas::resizeEvent(QResizeEvent*)
{
    if (viewTools)
    {
        viewTools->adjustSize();
        viewTools->move(width() - viewTools->width() - 8, height() - viewTools->height() - 8);
    }
}

QList<Object> Canvas::keyboardParts() const
{
    QList<Object> parts;
    for (auto val : workspace.value("graph").toObject().value("nodes").toArray())
    {
        auto n = val.toObject();
        auto id = n.value("id").toString();
        parts.append(Object{{"node", id}});
        for (bool out : {false, true})
            for (auto name : ports(n, out))
            {
                auto e = endpoint(id, name);
                e["output"] = out;
                parts.append(e);
            }
    }
    return parts;
}

bool Canvas::event(QEvent* event)
{
    if (event->type() == QEvent::FocusOut)
    {
        focusedPart = -1;
        update();
    }
    if (event->type() == QEvent::KeyPress)
    {
        auto key = static_cast<QKeyEvent*>(event)->key();
        auto parts = keyboardParts();
        if (key == Qt::Key_Tab || key == Qt::Key_Backtab)
        {
            const int next = focusedPart + (key == Qt::Key_Tab ? 1 : -1);
            if (next >= 0 && next < parts.size())
            {
                focusedPart = next;
                update();
                return true;
            }
        }
        if ((key == Qt::Key_Space || key == Qt::Key_Return) && focusedPart >= 0 && focusedPart < parts.size())
        {
            auto part = parts[focusedPart];
            bool out = part.take("output").toBool();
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

void Canvas::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.fillRect(rect(), QColor("#101b24"));
    p.setRenderHint(QPainter::Antialiasing);
    double spacing = 20 * scale();
    p.setPen(QColor("#34434e"));
    for (double x = std::fmod(translation().x(), spacing); x < width(); x += spacing)
        for (double y = std::fmod(translation().y(), spacing); y < height(); y += spacing)
            p.drawPoint(QPointF(x, y));
    p.translate(translation());
    p.scale(scale(), scale());
    auto g = workspace["graph"].toObject();
    auto selected = workspace["selection"];
    for (auto v : g["edges"].toArray())
    {
        auto e = v.toObject(), a = e["from"].toObject(), b = e["to"].toObject();
        curve(p, anchor(a, true), anchor(b, false),
              a["node"] == selected || b["node"] == selected ? "#8be1e6" : "#687f8c");
    }
    if (gesture == Wire && !source.isEmpty())
        curve(p, anchor(source, true), world(last), "#a3edf1");
    for (auto v : g["nodes"].toArray())
    {
        const auto n = v.toObject();
        QString id = n["id"].toString();
        // The card names the step and its algorithm, or the component and that it is one. A step this
        // registry does not know keeps the IDs it was saved with.
        const auto contract = contractOf(registry, n), algorithm = algorithmOf(registry, n);
        auto title = contract["title"].toString(), subtitle = algorithm["title"].toString();
        if (title.isEmpty())
            title = isInstance(n) ? n["component"].toObject().value("title").toString("Component")
                                  : n["contract"].toObject().value("id").toString();
        if (subtitle.isEmpty())
            subtitle = isInstance(n) ? QString("Component") : n["algorithm"].toObject().value("id").toString();
        auto ins = ports(n, false), outs = ports(n, true);
        p.save();
        p.translate(position(id));
        QRectF box(QPointF(), extent(n));
        p.setPen(QPen(QColor(id == selected ? "#8be1e6" : "#455664"), id == selected ? 2 : 1));
        p.setBrush(QColor("#172631"));
        p.drawRoundedRect(box, 4, 4);
        p.fillRect(box.adjusted(1.5, 1.5, -1.5, 47 - box.height()), QColor(id == selected ? "#274c56" : "#243a47"));
        QFont font = p.font();
        font.setPixelSize(14);
        font.setBold(true);
        p.setFont(font);
        p.setPen(QColor("#edf3f7"));
        p.drawText(QRectF(10, 4, 168, 21), Qt::AlignVCenter, p.fontMetrics().elidedText(title, Qt::ElideRight, 168));
        font.setPixelSize(12);
        font.setBold(false);
        p.setFont(font);
        p.setPen(QColor("#adbec9"));
        p.drawText(QRectF(10, 25, 168, 18), Qt::AlignLeft, subtitle);
        p.drawLine(QPointF(0, 47), QPointF(188, 47));
        for (bool out : {false, true})
        {
            auto names = out ? outs : ins;
            for (int i = 0; i < names.size(); ++i)
            {
                auto e = endpoint(id, names[i]);
                auto pt = anchor(e, out) - position(id);
                p.setPen(QColor("#dce8ee"));
                p.drawText(QRectF(10, pt.y() - 10, 168, 20), (out ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter,
                           names[i]);
                p.setBrush(e == source ? QColor("#ffffff") : QColor("#8be1e6"));
                p.setPen(Qt::NoPen);
                p.drawEllipse(pt, 4, 4);
            }
        }
        if (reports.contains(id))
        {
            p.setPen(QPen(stateColor(reports[id].toObject()["status"].toString()), 3));
            p.drawLine(box.bottomLeft() + QPointF(3, -1), box.bottomRight() - QPointF(3, 1));
        }
        p.restore();
    }
    if (hasFocus() && focusedPart >= 0)
    {
        auto parts = keyboardParts();
        if (focusedPart < parts.size())
        {
            auto part = parts[focusedPart];
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(QColor("#ddfbff"), 2, Qt::DashLine));
            if (part.contains("port"))
                p.drawEllipse(anchor(part, part["output"].toBool()), 8, 8);
            else
                p.drawRect(QRectF(position(part["node"].toString()), QSizeF(188, 48)));
        }
    }
}

void Canvas::commitView(QPointF pos, double z)
{
    setView({{"x", pos.x()}, {"y", pos.y()}, {"scale", z}});
}

void Canvas::zoom(double factor, QPointF center)
{
    double z = qBound(.25, scale() * factor, 2.);
    auto pos = center - world(center) * z;
    if (gesture == Pan)
    {
        origin = offset = pos;
        start = last = center;
        panScale = z;
        update();
        return;
    }
    commitView(pos, z);
}

void Canvas::fit()
{
    QRectF bounds;
    for (auto v : workspace["graph"].toObject()["nodes"].toArray())
    {
        auto n = v.toObject();
        bounds |= QRectF(position(n["id"].toString()), extent(n));
    }
    if (bounds.isEmpty())
        return;
    double z = qBound(.25, qMin((width() - 42) / bounds.width(), (height() - 42) / bounds.height()), 1.25);
    commitView(QPointF(width() / 2., height() / 2.) - bounds.center() * z, z);
}

void Canvas::mousePressEvent(QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton && e->button() != Qt::MiddleButton)
        return;
    focusedPart = -1;
    setFocus();
    last = start = e->position();
    auto p = world(start);
    auto in = hitPort(p, false), out = hitPort(p, true);
    if (e->button() == Qt::LeftButton)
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
            for (auto v : workspace["graph"].toObject()["edges"].toArray())
            {
                auto edge = v.toObject();
                auto to = edge["to"].toObject();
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
        moving = hitNode(p);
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

void Canvas::mouseMoveEvent(QMouseEvent* e)
{
    last = e->position();
    if (gesture == Move)
        offset = (origin + (last - start) / scale()).toPoint();
    if (gesture == Pan)
        offset = origin + last - start;
    update();
}

void Canvas::mouseReleaseEvent(QMouseEvent* e)
{
    if (gesture == Idle || (gesture == Wire && e->button() != Qt::LeftButton))
        return;
    mouseMoveEvent(e);
    auto old = gesture;
    gesture = Idle;
    if (old == Move && offset != origin)
        moveNode(moving, offset);
    if (old == Pan)
        commitView(offset, panScale);
    if (old == Wire)
    {
        const auto cursor = world(last);
        const QPoint pixel(qFloor(last.x()), qFloor(last.y()));
        const bool onCanvas = rect().contains(pixel) && !childAt(pixel);
        const auto dst = onCanvas ? hitPort(cursor, false) : Object{};
        const bool dragged = (last - start).manhattanLength() > 5;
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

void Canvas::wheelEvent(QWheelEvent* e)
{
    zoom(e->angleDelta().y() > 0 ? 1.12 : 1 / 1.12, e->position());
    e->accept();
}

void Canvas::keyPressEvent(QKeyEvent* e)
{
    QPointF delta;
    switch (e->key())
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
        if (!e->isAutoRepeat())
            remove(workspace["selection"].toString());
        return;
    default:
        QWidget::keyPressEvent(e);
        return;
    }
    if (gesture == Pan)
    {
        origin += delta;
        offset += delta;
    }
    auto retained = workspace["viewport"].toObject();
    commitView(point(retained) + delta, retained["scale"].toDouble());
}

void Canvas::contextMenuEvent(QContextMenuEvent* e)
{
    auto local = e->reason() == QContextMenuEvent::Keyboard ? rect().center() : e->pos();
    auto pt = world(local);
    QMenu menu(this);
    for (auto s : registry.steps())
    {
        auto r = s.descriptor;
        menu.addAction(r["title"].toString(), [=] { add(r, pt); });
    }
    auto target = hitNode(pt);
    if (!target.isEmpty())
    {
        menu.addSeparator();
        menu.addAction("Remove node", [=] { remove(target); })
            ->setEnabled(workspace["graph"].toObject()["nodes"].toArray().size() > 1);
    }
    menu.exec(mapToGlobal(local));
}
} // namespace smartflow
