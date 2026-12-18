#include "canvasWidget.h"
#include "../../flow/graphTypes.h"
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
static QPointF point(Object value)
{
    return {value["x"].toDouble(), value["y"].toDouble()};
}

CanvasWidget::CanvasWidget(const Registry& sourceRegistry, Object initialWorkspace, QWidget* parent)
    : QWidget(parent), registry(sourceRegistry), workspace(std::move(initialWorkspace))
{
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName("Graph canvas");
    setObjectName("canvas");
    setMouseTracking(true);
}

double CanvasWidget::scale() const
{
    return gesture.phase == Phase::Pan ? gesture.panScale
                                       : workspace.value("viewport").toObject()["scale"].toDouble(.75);
}

QPointF CanvasWidget::translation() const
{
    return gesture.phase == Phase::Pan ? gesture.offset : point(workspace.value("viewport").toObject());
}

QPointF CanvasWidget::world(QPointF screenPoint) const
{
    return (screenPoint - translation()) / scale();
}

QPointF CanvasWidget::position(QString id) const
{
    return gesture.phase == Phase::Move && id == gesture.moving
               ? gesture.offset
               : point(workspace.value("positions").toObject()[id].toObject());
}

QStringList CanvasWidget::ports(Object node, bool output) const
{
    // A registered step or a component instance: one port per declared input and output, by name.
    const Object stepType{stepTypeOf(registry, node)};
    if (!stepType.isEmpty())
        return (output ? outputsOf(stepType) : stepType["inputs"].toObject()).keys();
    QStringList names;
    for (const QJsonValue& edgeValue : workspace.value("graph").toObject()["edges"].toArray())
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

// Pick execution colors for the card surface so they remain visible in light and dark themes.
static QColor stateColor(const QString& status, bool lightCard)
{
    if (status == "failed")
        return lightCard ? "#641908" : "#f08e78";
    if (status == "skipped")
        return lightCard ? "#2b3338" : "#73818b";
    return lightCard ? "#103a27" : "#85d5ae"; // waiting, ready, running, reused, complete, cancelled
}

QPointF CanvasWidget::anchor(Object portEndpoint, bool output) const
{
    Object node{findNode(workspace.value("graph").toObject(), portEndpoint["node"].toString())};
    qsizetype portIndex{ports(node, output).indexOf(portEndpoint["port"].toString())};
    return position(portEndpoint["node"].toString()) +
           QPointF(output ? 188 : 0, 48 + 21 * (qMax(0, int(portIndex)) + .5));
}

Object CanvasWidget::hitPort(QPointF graphPoint, bool out) const
{
    for (const QJsonValue& nodeValue : workspace.value("graph").toObject()["nodes"].toArray())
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
    auto nodes{workspace.value("graph").toObject()["nodes"].toArray()};
    for (qsizetype i{nodes.size()}; i > 0; --i)
    {
        auto node{nodes[i - 1].toObject()};
        QString id{node["id"].toString()};
        if (QRectF(position(id), extent(node)).contains(graphPoint))
            return id;
    }
    return {};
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
        QList<Object> parts{keyboardParts()};
        if (key == Qt::Key_Tab || key == Qt::Key_Backtab)
        {
            const qsizetype next{parts.indexOf(focusedPart) + (key == Qt::Key_Tab ? 1 : -1)};
            if (next >= 0 && next < parts.size())
            {
                focusedPart = parts[next];
                update();
                return true;
            }
        }
        if ((key == Qt::Key_Space || key == Qt::Key_Return) && !focusedPart.isEmpty())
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
    gesture = {};
    focusedPart = {};
    update();
}

void CanvasWidget::setWorkspace(Object nextWorkspace, bool documentChanged)
{
    workspace = std::move(nextWorkspace);
    if (documentChanged)
    {
        gesture = {};
        if (!focusedPart.isEmpty() && !keyboardParts().contains(focusedPart))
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
    double spacing{20 * scale()};
    QColor grid{canvasText};
    grid.setAlphaF(.35);
    painter.setPen(grid);
    for (double x{std::fmod(translation().x(), spacing)}; x < width(); x += spacing)
        for (double y{std::fmod(translation().y(), spacing)}; y < height(); y += spacing)
            painter.drawPoint(QPointF(x, y));
    // Draw connections and nodes in graph coordinates after the viewport grid.
    painter.translate(translation());
    painter.scale(scale(), scale());
    auto graph{workspace.value("graph").toObject()};
    QJsonValue selected{workspace.value("selection")};
    for (const QJsonValue& value : graph["edges"].toArray())
    {
        auto edge{value.toObject()};
        auto sourceEndpoint{edge["from"].toObject()};
        auto targetEndpoint{edge["to"].toObject()};
        curve(painter, anchor(sourceEndpoint, true), anchor(targetEndpoint, false),
              sourceEndpoint["node"] == selected || targetEndpoint["node"] == selected ? accent : canvasText);
    }
    if (gesture.phase == Phase::Wire)
        curve(painter, anchor(gesture.source, true), world(gesture.last), accent);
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
    for (const QJsonValue& value : graph["nodes"].toArray())
    {
        const auto node{value.toObject()};
        QString id{node["id"].toString()};
        // The card names the step and its algorithm, or the component and that it is one. A step this
        // registry does not know keeps the IDs it was saved with.
        const Object stepType{stepTypeOf(registry, node)};
        const Object algorithm{algorithmOf(registry, node)};
        auto title{stepType["title"].toString()};
        auto subtitle{algorithm["title"].toString()};
        if (title.isEmpty())
            title = isInstance(node) ? node["component"].toObject().value("title").toString("Component")
                                     : node["stepType"].toObject().value("id").toString();
        if (subtitle.isEmpty())
            subtitle = isInstance(node) ? QString("Component") : node["algorithm"].toObject().value("id").toString();
        QStringList ins{ports(node, false)};
        QStringList outs{ports(node, true)};
        painter.save();
        painter.translate(position(id));
        QRectF box{QPointF(), extent(node)};
        const bool selectedCard{id == selected};
        painter.setPen(QPen(selectedCard ? accent : outline, selectedCard ? 2 : 1));
        painter.setBrush(colors.brush(QPalette::Base));
        painter.drawRoundedRect(box, 4, 4);
        painter.fillRect(box.adjusted(1.5, 1.5, -1.5, 47 - box.height()),
                         colors.brush(selectedCard ? QPalette::Highlight : QPalette::Button));
        painter.setPen(colors.color(selectedCard ? QPalette::HighlightedText : QPalette::ButtonText));
        painter.setFont(titleFont);
        painter.drawText(QRectF(10, 4, 168, 21), Qt::AlignVCenter, titleMetrics.elidedText(title, Qt::ElideRight, 168));
        painter.setFont(cardFont);
        painter.drawText(QRectF(10, 25, 168, 18), Qt::AlignVCenter,
                         cardMetrics.elidedText(subtitle, Qt::ElideRight, 168));
        painter.setPen(outline);
        painter.drawLine(QPointF(0, 47), QPointF(188, 47));
        for (bool out : {false, true})
        {
            QStringList names{out ? outs : ins};
            for (int i{0}; i < names.size(); ++i)
            {
                Object portEndpoint{endpoint(id, names[i])};
                QPointF pt{anchor(portEndpoint, out) - position(id)};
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
    if (hasFocus() && !focusedPart.isEmpty())
    {
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(canvasText, 2, Qt::DashLine));
        if (focusedPart.contains("port"))
            painter.drawEllipse(anchor(focusedPart, focusedPart["output"].toBool()), 8, 8);
        else
            painter.drawRect(QRectF(position(focusedPart["node"].toString()), QSizeF(188, 48)));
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
    double zoomLevel{qBound(.25, scale() * factor, 2.)};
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
    QRectF bounds;
    for (const QJsonValue& nodeValue : workspace.value("graph").toObject()["nodes"].toArray())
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
    Object in{hitPort(graphPoint, false)};
    Object out{hitPort(graphPoint, true)};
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
        next.moving = hitNode(graphPoint);
        if (!next.moving.isEmpty())
        {
            next.origin = next.offset = position(next.moving);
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
    Object target{onCanvas ? hitPort(cursor, false) : Object{}};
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
    if (!finished.previous.isEmpty() && onCanvas && hitNode(cursor).isEmpty() && hitPort(cursor, true).isEmpty())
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
    zoom(event->angleDelta().y() > 0 ? 1.12 : 1 / 1.12, event->position());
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
            erase(workspace.value("selection").toString());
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
    auto retained{workspace.value("viewport").toObject()};
    commitView(point(retained) + delta, retained["scale"].toDouble());
}

void CanvasWidget::contextMenuEvent(QContextMenuEvent* event)
{
    const bool keyboard{event->reason() == QContextMenuEvent::Keyboard};
    const QPoint local{keyboard ? rect().center() : event->pos()};
    const QPointF pt{world(local)};
    const Object graph{workspace.value("graph").toObject()};
    QString target{hitNode(pt)};
    if (keyboard && !workspace.value("selection").toString().isEmpty())
        target = workspace.value("selection").toString();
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
            workspace.value("selection").toString() == target)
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
