#include "support.h"
#include "../../src/workspace/ui/canvasScene.h"
#include "../../src/workspace/ui/canvasWidget.h"
#include "../../src/workspace/ui/workspaceViewerPanel.h"
#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <smartflow/project.h>
#include <smartflow/workspaceData.h>
#include <QScopeGuard>
#include <QtWidgets>
#include <cmath>

using namespace smartflow;

/// @brief Cards, ports, wires and gestures on the canvas.
class CanvasTests final : public WorkspaceTest
{
    Q_OBJECT

    // What the canvas tells a screen reader, in order.
    inline static QStringList described;
    inline static QStringList announced;

    static void recordAccessibility(QAccessibleEvent* event)
    {
        const auto widget{qobject_cast<QWidget*>(event->object())};
        if (!widget || widget->objectName() != "canvas")
            return;
        if (event->type() == QAccessible::DescriptionChanged)
            described << widget->accessibleDescription();
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        if (event->type() == QAccessible::Announcement)
            announced << static_cast<QAccessibleAnnouncementEvent*>(event)->message();
#endif
    }

    // A row of the canvas, one entry for each pixel: whether it differs from the card.
    static QList<bool> inkInRow(QWidget* canvas, const QRect& row)
    {
        const QImage image{canvas->grab(row).toImage().scaled(row.size())};
        const QColor card{canvas->palette().color(QPalette::Base)};
        QList<bool> ink(image.width());
        for (int x{0}; x < image.width(); ++x)
            for (int y{0}; y < image.height(); ++y)
                ink[x] = ink[x] || qAbs(qGray(image.pixel(x, y)) - qGray(card.rgb())) > 40;
        return ink;
    }

    // The part of the row that the name covers, and the widest gap between two marks in it.
    struct Ink
    {
        qsizetype first{-1};
        qsizetype last{-1};
        qsizetype widestGap{0};
    };

    static Ink measure(const QList<bool>& row)
    {
        Ink ink;
        for (qsizetype x{0}; x < row.size(); ++x)
        {
            if (!row[x])
                continue;
            if (ink.first < 0)
                ink.first = x;
            else
                ink.widestGap = qMax(ink.widestGap, x - ink.last - 1);
            ink.last = x;
        }
        return ink;
    }

    static double contrast(QColor first, QColor second)
    {
        const auto luminance{
            [](QColor color)
            {
                const auto linear{[](double part)
                                  { return part <= .04045 ? part / 12.92 : std::pow((part + .055) / 1.055, 2.4); }};
                return .2126 * linear(color.redF()) + .7152 * linear(color.greenF()) + .0722 * linear(color.blueF());
            }};
        const double a{luminance(first)};
        const double b{luminance(second)};
        return (qMax(a, b) + .05) / (qMin(a, b) + .05);
    }

    // Opens the context menu at this point and calls `use` with it. The menu closes afterwards.
    static void withContextMenu(QWidget* canvas, QContextMenuEvent::Reason reason, QPoint at,
                                std::function<void(QMenu*)> use)
    {
        QTimer::singleShot(0, qApp,
                           [use]
                           {
                               const QPointer<QMenu> menu{qobject_cast<QMenu*>(QApplication::activePopupWidget())};
                               QVERIFY(menu);
                               const auto dismiss{qScopeGuard(
                                   [&]
                                   {
                                       if (menu)
                                           menu->close();
                                   })};
                               use(menu);
                           });
        QContextMenuEvent event{reason, at, canvas->mapToGlobal(at)};
        QApplication::sendEvent(canvas, &event);
    }

    // Takes the entry at the end of this path through the submenus with the keyboard.
    static void choose(QMenu* menu, const QStringList& path)
    {
        for (const QString& text : path)
        {
            QAction* action{entry(menu, text)};
            QVERIFY2(action, qPrintable(text));
            menu->setActiveAction(action);
            QTest::keyClick(menu, action->menu() ? Qt::Key_Right : Qt::Key_Return);
            menu = action->menu();
        }
    }

    // Two cards at 100%, and what the canvas asks for in `seen`.
    static std::unique_ptr<CanvasWidget> menuCanvas(const smartflow::Registry& registry, const Object& workspace,
                                                    QStringList& seen)
    {
        auto c{std::make_unique<CanvasWidget>(registry, workspace)};
        c->resize(500, 300);
        c->add = [&seen](Object stepType, QPointF at)
        { seen << QString("add %1 at %2,%3").arg(stepType["id"].toString()).arg(at.x()).arg(at.y()); };
        c->remove = [&seen](QString id) { seen << "remove " + id; };
        c->select = [&seen](QString id) { seen << "select " + id; };
        c->viewPort = [&seen](const ViewerPort& port) { seen << "view " + port.name; };
        c->show();
        return c;
    }

    static Object menuWorkspace(const QString& selection)
    {
        Object workspace{
            placed({node("source", "number.source", "constant"), node("scale", "number.scale", "multiply-native")}, {},
                   {{"source", {10, 10}}, {"scale", {200, 120}}})};
        workspace["selection"] = selection;
        return workspace;
    }

  private slots:

    void contextInsertDragDeleteUndo()
    {
        WorkflowWorkspaceWidget e{opts()};
        show(e);
        QWidget* c{canvas(e)};
        QPoint click{280, 185};
        QTest::keyClick(c, Qt::Key_Left);
        wheel(c, click);
        auto view{e.workspace()["viewport"].toObject()};
        auto z{view["scale"].toDouble()};
        QContextMenuEvent menuEvent{QContextMenuEvent::Mouse, click, c->mapToGlobal(click)};
        QTimer::singleShot(20,
                           []
                           {
                               auto m{qobject_cast<QMenu*>(QApplication::activePopupWidget())};
                               QVERIFY(m);
                               const auto dismiss{qScopeGuard([&] { m->close(); })};
                               QCOMPARE(m->actions().size(), 2);
                               QVERIFY(entry(m, "Number source"));
                               QVERIFY(entry(m, "Scale number"));
                               QTest::keyClick(m, Qt::Key_Down);
                               QTest::keyClick(m, Qt::Key_Return);
                           });
        QApplication::sendEvent(c, &menuEvent);
        QCOMPARE(e.activeGraph()["nodes"].toArray().size(), 3);
        auto id{e.workspace()["selection"].toString()};
        auto pos{e.workspace()["positions"].toObject()[id].toObject()};
        QVERIFY(qAbs(pos["x"].toDouble() - (click.x() - view["x"].toDouble()) / z) < .001);
        QVERIFY(qAbs(pos["y"].toDouble() - (click.y() - view["y"].toDouble()) / z) < .001);
        auto point{[&](double x, double y)
                   { return QPoint(qRound(x * z + view["x"].toDouble()), qRound(y * z + view["y"].toDouble())); }};
        // Drag the original connected source and check both its stable edge and position.
        auto edges = e.activeGraph()["edges"].toArray();
        drag(c, point(45, 34), point(105, 74));
        Object before{e.workspace()};
        QCOMPARE(before["selection"].toString(), "source");
        QCOMPARE(e.activeGraph()["edges"].toArray(), edges);
        QVERIFY(before["positions"].toObject()["source"].toObject()["x"].toDouble() > 70);
        QTest::keyClick(c, Qt::Key_Delete);
        QVERIFY(e.activeGraph()["edges"].toArray().isEmpty());
        e.undo();
        QCOMPARE(e.activeGraph(), before["graph"].toObject());
        QCOMPARE(e.workspace()["positions"], before["positions"]);
        e.redo();
        QCOMPARE(e.activeGraph()["nodes"].toArray().size(), 2);
        QTest::keyClick(c, Qt::Key_Delete);
        QTest::keyClick(c, Qt::Key_Delete);
        QCOMPARE(e.activeGraph()["nodes"].toArray().size(), 1);
    }

    // While the menu is open, a timer or a finished run can make the host change the document or delete the canvas.
    // So can the selection that viewing a port makes first. The choice then does nothing.
    void contextMenuChecksTheDocumentBeforeActing_data()
    {
        QTest::addColumn<QPoint>("at");
        QTest::addColumn<QStringList>("choice");
        QTest::addColumn<QString>("change");
        QTest::addColumn<bool>("onSelection");
        QTest::addColumn<QStringList>("expected");
        const QPoint free{60, 200};
        const QPoint card{45, 35};
        const QStringList insert{"Scale number"};
        const QStringList remove{"Remove node"};
        const QStringList view{"View port", "Outputs", "number"};
        QTest::newRow("insert") << free << insert << "" << false << QStringList{"add number.scale at 60,200"};
        QTest::newRow("remove") << card << remove << "" << false << QStringList{"remove source"};
        QTest::newRow("view") << card << view << "" << false << QStringList{"select source", "view number"};
        for (const char* change : {"edited", "replaced", "deleted"})
        {
            QTest::addRow("insert, %s while open", change) << free << insert << change << false << QStringList{};
            QTest::addRow("remove, %s while open", change) << card << remove << change << false << QStringList{};
            QTest::addRow("view, %s while open", change) << card << view << change << false << QStringList{};
        }
        for (const char* change : {"edited", "replaced", "deleted", "deselected"})
            QTest::addRow("view, %s on selection", change)
                << card << view << change << true << QStringList{"select source"};
    }

    void contextMenuChecksTheDocumentBeforeActing()
    {
        QFETCH(QPoint, at);
        QFETCH(QStringList, choice);
        QFETCH(QString, change);
        QFETCH(bool, onSelection);
        QFETCH(QStringList, expected);
        const WorkflowWorkspaceWidgetOptions options{opts()};
        const Object before{menuWorkspace("scale")};
        const Object selected{menuWorkspace("source")};
        QStringList seen;
        std::unique_ptr<CanvasWidget> c{menuCanvas(options.registry, before, seen)};
        const auto host{[&](Object workspace)
                        {
                            if (change == "deleted")
                                c.reset();
                            else if (change == "replaced") // by an equal document
                            {
                                c->resetInteraction();
                                c->setWorkspace(workspace, true);
                            }
                            else if (change == "edited")
                            {
                                Object graph{workspace["graph"].toObject()};
                                graph["annotation"] = "edited";
                                workspace["graph"] = graph;
                                c->setWorkspace(workspace, true);
                            }
                        }};
        c->select = [&](QString id)
        {
            seen << "select " + id;
            c->setWorkspace(change == "deselected" ? before : selected, false);
            if (onSelection)
                host(selected);
        };
        withContextMenu(c.get(), QContextMenuEvent::Mouse, at,
                        [&](QMenu* menu)
                        {
                            const QPointer<QMenu> open{menu};
                            if (!onSelection)
                                host(before);
                            QCOMPARE(open.isNull(), change == "deleted" && !onSelection);
                            if (open)
                                choose(open, choice);
                        });
        QCOMPARE(seen, expected);
        QCOMPARE(!c, change == "deleted");
    }

    void contextMenuKeyOpensOnTheSelectedNode()
    {
        const WorkflowWorkspaceWidgetOptions options{opts()};
        // The middle of the canvas is on the card of "scale".
        for (const QString selection : {"source", ""})
        {
            QStringList seen;
            const std::unique_ptr<CanvasWidget> c{menuCanvas(options.registry, menuWorkspace(selection), seen)};
            withContextMenu(c.get(), QContextMenuEvent::Keyboard, {1, 1},
                            [](QMenu* menu) { choose(menu, {"Remove node"}); });
            QCOMPARE(seen, QStringList{selection.isEmpty() ? "remove scale" : "remove source"});
        }
    }

    void contextMenuKeepsTheLastNode()
    {
        const WorkflowWorkspaceWidgetOptions options{opts()};
        QStringList seen;
        const std::unique_ptr<CanvasWidget> c{menuCanvas(
            options.registry, placed({node("source", "number.source", "constant")}, {}, {{"source", {10, 10}}}), seen)};
        bool enabled{true};
        withContextMenu(c.get(), QContextMenuEvent::Mouse, {45, 35},
                        [&](QMenu* menu) { enabled = entry(menu, "Remove node")->isEnabled(); });
        QVERIFY(!enabled);
    }

    void wireTracksNodeDuringDrag()
    {
        WorkflowWorkspaceWidget e{opts()};
        show(e);
        QWidget* c{canvas(e)};
        setDarkCanvasPalette(c);
        // The cubic is symmetric at t=0.5. Moving one endpoint down 60 screen pixels
        // moves its midpoint down 30 pixels, including during the uncommitted drag.
        QVERIFY(wirePainted(c, {176, 71}));
        QTest::mousePress(c, Qt::LeftButton, {}, QPoint(40, 38));
        QTest::mouseMove(c, {40, 98});
        QVERIFY(wirePainted(c, {176, 101}));
        QVERIFY(!wirePainted(c, {176, 71}));
        QTest::mouseRelease(c, Qt::LeftButton, {}, QPoint(40, 98));
        QVERIFY(wirePainted(c, {176, 101}));
        e.undo();
        QVERIFY(wirePainted(c, {176, 71}));
    }

    void dragConnectedInputToDisconnect()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        Object firstEdge{wire("source", "number", "a")};
        auto savedInput{firstEdge["to"].toObject()};
        savedInput["future"] = "retained endpoint data";
        firstEdge["to"] = savedInput;
        const Object otherEdge{wire("source", "number", "b")};
        const Object graph{
            graphOf("fan-out",
                    {node("source", "number.source", "constant"), node("a", "number.scale", "multiply-native"),
                     node("b", "number.scale", "multiply-native"), node("spare", "number.scale", "multiply-native")},
                    {firstEdge, otherEdge})};
        o.initialWorkflowData = {{"workspaceVersion", 1},
                                 {"graph", graph},
                                 {"positions", Object{{"source", Object{{"x", 20}, {"y", 20}}},
                                                      {"a", Object{{"x", 260}, {"y", 20}}},
                                                      {"b", Object{{"x", 260}, {"y", 145}}},
                                                      {"spare", Object{{"x", 260}, {"y", 270}}}}},
                                 {"viewport", Object{{"x", 0}, {"y", 0}, {"scale", 1}}}};
        WorkflowWorkspaceWidget e{o};
        show(e);
        QWidget* c{canvas(e)};
        QSignalSpy changes{&e, &WorkflowWorkspaceWidget::workspaceChanged};
        const QPoint source{208, 79};
        const QPoint input{260, 79};
        const QPoint spare{260, 329};
        const QPoint empty{130, 170};
        const auto initialPositions{e.workspace()["positions"].toObject()};

        QTest::mouseClick(c, Qt::LeftButton, {}, input);
        drag(c, input, input + QPoint(18, 0)); // Still on the original input.
        drag(c, input, empty, true);
        drag(c, input, {300, 160});            // Another card's header.
        drag(c, input, source + QPoint(4, 0)); // Outside the card, but still on its output port.
        drag(c, input, {-20, 200});
        drag(c, source, empty);           // An output drag has no incoming edge to remove.
        QCOMPARE(e.activeGraph(), graph); // Including the original edge order.
        QCOMPARE(changes.size(), 0);

        Object disconnected{graph};
        disconnected["edges"] = Array{otherEdge};
        drag(c, input, empty);
        QCOMPARE(e.activeGraph(), disconnected);
        QCOMPARE(e.workspace()["positions"].toObject(), initialPositions);
        QCOMPARE(changes.size(), 1);
        e.undo();
        QCOMPARE(e.activeGraph(), graph);
        e.redo();
        QCOMPARE(e.activeGraph(), disconnected);
        e.undo();
        QCOMPARE(e.activeGraph(), graph);

        Object rewired{graph};
        rewired["edges"] = Array{otherEdge, wire("source", "number", "spare")};
        drag(c, input, spare);
        QCOMPARE(e.activeGraph(), rewired);
    }

    void canvasGestureCannotCrossDocumentReplacement_data()
    {
        QTest::addColumn<QString>("phase");
        QTest::newRow("armed") << QString{"armed"};
        QTest::newRow("pan") << QString{"pan"};
        QTest::newRow("move") << QString{"move"};
        QTest::newRow("rewire") << QString{"rewire"};
        QTest::newRow("undo") << QString{"undo"};
        QTest::newRow("switch") << QString{"switch"};
    }

    void canvasGestureCannotCrossDocumentReplacement()
    {
        QFETCH(QString, phase);
        WorkflowWorkspaceWidgetOptions options{opts()};
        if (phase == "armed" || phase == "undo" || phase == "switch")
        {
            auto graph{options.initialWorkflowData["graph"].toObject()};
            graph["edges"] = Array{};
            options.initialWorkflowData["graph"] = graph;
        }
        WorkflowWorkspaceWidget workspaceWidget{std::move(options)};
        show(workspaceWidget);
        QWidget* graphCanvas{canvas(workspaceWidget)};
        const QPoint source{161, 71};
        const QPoint input{190, 71};
        if (phase == "undo")
        {
            Object changed{workspaceWidget.workspace()};
            auto graph{changed["graph"].toObject()};
            graph["annotation"] = "changed";
            changed["graph"] = graph;
            QVERIFY(workspaceWidget.loadDocument(changed));
        }
        else if (phase == "switch")
        {
            Object project{twoGraphs(workspaceWidget.activeGraph())};
            auto graphs = project["graphs"].toArray();
            Object second{workspaceWidget.activeGraph()};
            second["id"] = "second";
            graphs[1] = second;
            project["graphs"] = graphs;
            QVERIFY(workspaceWidget.loadDocument(project));
        }

        const Object before{workspaceWidget.project()};
        if (phase == "armed" || phase == "undo" || phase == "switch")
        {
            QTest::mouseClick(graphCanvas, Qt::LeftButton, {}, source);
            if (phase == "undo")
                workspaceWidget.undo();
            else if (phase == "switch")
                QVERIFY(workspaceWidget.setActiveGraph("second"));
            else
                QVERIFY(workspaceWidget.loadDocument(before));
            QTest::mouseClick(graphCanvas, Qt::LeftButton, {}, input);
            QVERIFY(workspaceWidget.activeGraph()["edges"].toArray().isEmpty());
            return;
        }
        QPoint start{110, 125};
        if (phase == "move")
            start = {218, 37};
        else if (phase == "rewire")
            start = input;
        const QPoint release{120, 180};
        QTest::mousePress(graphCanvas, Qt::LeftButton, {}, start);
        QTest::mouseMove(graphCanvas, release);
        QVERIFY(workspaceWidget.loadDocument(before));
        QTest::mouseRelease(graphCanvas, Qt::LeftButton, {}, release);
        QCOMPARE(workspaceWidget.project(), before);
    }

    // The middle button does nothing while a left-button wire drag is in progress, so the drag keeps
    // its own outcome and leaves no wire armed for a later click on an input.
    void middleButtonDuringWireDrag()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        const Object graph{
            graphOf("fan-out",
                    {node("source", "number.source", "constant"), node("a", "number.scale", "multiply-native"),
                     node("spare", "number.scale", "multiply-native")},
                    {wire("source", "number", "a")})};
        o.initialWorkflowData = {{"workspaceVersion", 1},
                                 {"graph", graph},
                                 {"positions", Object{{"source", Object{{"x", 20}, {"y", 20}}},
                                                      {"a", Object{{"x", 260}, {"y", 20}}},
                                                      {"spare", Object{{"x", 260}, {"y", 270}}}}},
                                 {"viewport", Object{{"x", 0}, {"y", 0}, {"scale", 1}}}};
        WorkflowWorkspaceWidget e{o};
        show(e);
        QWidget* c{canvas(e)};
        const Object viewport{e.workspace()["viewport"].toObject()};
        QSignalSpy changes{&e, &WorkflowWorkspaceWidget::workspaceChanged};
        const QPoint source{208, 79};
        const QPoint input{260, 79};
        const QPoint spare{260, 329};
        const QPoint empty{130, 170};
        QTest::mousePress(c, Qt::LeftButton, {}, source);
        QTest::mouseMove(c, empty);
        QTest::mousePress(c, Qt::MiddleButton, {}, empty);
        QTest::mouseMove(c, empty + QPoint(40, 30));
        QTest::mouseRelease(c, Qt::MiddleButton, {}, empty + QPoint(40, 30));
        QTest::mouseRelease(c, Qt::LeftButton, {}, empty);
        const QString dropped{banner(e)};
        // A click on the free input selects its step. Before the fix it connected the source to it.
        const Object shown{e.workspace()["viewport"].toObject()};
        QTest::mouseClick(c, Qt::LeftButton, {}, spare + QPoint(shown["x"].toInt(), shown["y"].toInt()));
        QCOMPARE(e.activeGraph(), graph);
        QCOMPARE(e.workspace()["selection"].toString(), "spare");
        QCOMPARE(shown, viewport);   // the middle button did not pan
        QCOMPARE(changes.size(), 1); // only the selection
        QVERIFY(dropped.contains("Drop on a compatible input port."));
        // Dragging a connected input off still disconnects it when the middle button is pressed on the way.
        QTest::mousePress(c, Qt::LeftButton, {}, input);
        QTest::mouseMove(c, empty);
        QTest::mousePress(c, Qt::MiddleButton, {}, empty);
        QTest::mouseRelease(c, Qt::MiddleButton, {}, empty);
        QTest::mouseRelease(c, Qt::LeftButton, {}, empty);
        QVERIFY(e.activeGraph()["edges"].toArray().isEmpty());
        QCOMPARE(e.workspace()["viewport"].toObject(), viewport);
        e.undo();
        QCOMPARE(e.activeGraph(), graph);
        // A middle-button pan alone still moves the view.
        QTest::mousePress(c, Qt::MiddleButton, {}, empty);
        QTest::mouseMove(c, empty + QPoint(40, 30));
        QTest::mouseRelease(c, Qt::MiddleButton, {}, empty + QPoint(40, 30));
        QCOMPARE(e.workspace()["viewport"].toObject()["x"].toDouble(), viewport["x"].toDouble() + 40);
        // A popup that takes the mouse during a wire drag cancels it. The canvas loses the mouse and the
        // release goes to the popup, so a later middle-button pan and click on a free input connect nothing.
        const Object panned{e.workspace()["viewport"].toObject()};
        const QPoint offset{qRound(panned["x"].toDouble()), qRound(panned["y"].toDouble())};
        const Object before{e.activeGraph()};
        QTest::mousePress(c, Qt::LeftButton, {}, source + offset);
        QTest::mouseMove(c, empty + offset);
        QEvent ungrab{QEvent::UngrabMouse};
        QCoreApplication::sendEvent(c, &ungrab);
        QWidget* popup{e.findChild<QLabel*>("banner")};
        QTest::mouseRelease(popup, Qt::LeftButton, {}, QPoint(1, 1));
        QTest::mousePress(c, Qt::MiddleButton, {}, empty + offset);
        QTest::mouseMove(c, empty + offset + QPoint(10, 10));
        QTest::mouseRelease(c, Qt::MiddleButton, {}, empty + offset + QPoint(10, 10));
        const Object afterPan{e.workspace()["viewport"].toObject()};
        QCOMPARE(afterPan["x"].toDouble(), panned["x"].toDouble() + 10);
        QTest::mouseClick(c, Qt::LeftButton, {},
                          spare + QPoint(qRound(afterPan["x"].toDouble()), qRound(afterPan["y"].toDouble())));
        QCOMPARE(e.activeGraph(), before);
        QCOMPARE(e.workspace()["selection"].toString(), "spare");
    }

    void canvasScenePlacesCardsPortsAndWires()
    {
        const WorkflowWorkspaceWidgetOptions options{opts()};
        CanvasScene scene{options.registry};
        QVERIFY(scene.bounds().isEmpty());
        scene.update(
            placed({node("source", "number.source", "constant"), node("scale", "number.scale", "multiply-native")},
                   {wire("source", "number", "scale")}, {{"source", {20, 20}}, {"scale", {260, 40}}}));
        QCOMPARE(scene.cards().size(), 2);
        const CanvasScene::Card& scale{scene.cards().last()};
        QCOMPARE(scale.title, QString("Scale number"));
        QCOMPARE(scale.subtitle, QString("Native"));
        QCOMPARE(scale.inputs, QStringList{"number"});
        QCOMPARE(scale.rect(), QRectF(260, 40, 188, 79));
        QCOMPARE(scene.bounds(), QRectF(20, 20, 428, 99));

        // The wire runs from the right edge of one card to the left edge of the other.
        const Object output{endpoint("source", "number")};
        const Object input{endpoint("scale", "number")};
        const QList<CanvasScene::Wire> wires{scene.wires()};
        QCOMPARE(wires.size(), 1);
        QCOMPARE(wires[0].source, QString("source"));
        QCOMPARE(wires[0].target, QString("scale"));
        QCOMPARE(wires[0].from, QPointF(208, 78.5));
        QCOMPARE(wires[0].to, QPointF(260, 98.5));
        QCOMPARE(scene.anchor(output, true), wires[0].from);
        QCOMPARE(scene.anchor(input, false), wires[0].to);

        // A port takes the mouse a little outside its card, and further inside.
        QCOMPARE(scene.portAt({214, 78}, true), output);
        QCOMPARE(scene.portAt({162, 78}, true), output);
        QVERIFY(scene.portAt({216, 78}, true).isEmpty());
        QVERIFY(scene.portAt({160, 78}, true).isEmpty());
        QCOMPARE(scene.portAt({254, 98}, false), input);
        QCOMPARE(scene.portAt({306, 98}, false), input);
        QVERIFY(scene.portAt({254, 98}, true).isEmpty());
        QCOMPARE(scene.cardAt({30, 30}), QString("source"));
        QCOMPARE(scene.cardAt({214, 78}), QString());

        Object focusedOutput{output};
        focusedOutput["output"] = true;
        QCOMPARE(scene.keyboardParts().size(), 5);
        QCOMPARE(scene.keyboardParts()[0], Object({{"node", "source"}}));
        QCOMPARE(scene.keyboardParts()[1], focusedOutput);
    }

    void canvasSceneHandlesDamagedGraphs()
    {
        const WorkflowWorkspaceWidgetOptions options{lab()};
        CanvasScene scene{options.registry};
        // A step that is not registered shows the ports its wires use, in their order.
        Object named{wire("source", "number", "gone")};
        named["to"] = endpoint("gone", "zeta");
        scene.update(placed({node("source", "number.source", "constant"), node("gone", "host.gone", "removed")},
                            {named, wire("source", "number", "gone"), wire("missing", "number", "source")},
                            {{"source", {0, 0}}, {"gone", {300, 0}}}));
        const CanvasScene::Card& gone{scene.cards().last()};
        QCOMPARE(gone.title, QString("host.gone"));
        QCOMPARE(gone.subtitle, QString("removed"));
        QCOMPARE(gone.inputs, QStringList({"zeta", "number"}));
        QVERIFY(gone.outputs.isEmpty());
        QCOMPARE(gone.size, QSizeF(188, 100));
        QCOMPARE(scene.anchor(endpoint("gone", "number"), false), QPointF(300, 79.5));
        // A wire from a missing step starts at the origin. A missing port uses the first row.
        QCOMPARE(scene.wires().last().from, QPointF(188, 58.5));
        QCOMPARE(scene.wires().last().to, QPointF(0, 58.5));

        // Cards with the same ID share a position, and their wires go to the first one. The top card takes a
        // click on the cards, and the first port takes a click on the ports.
        scene.update(placed({node("twin", "number.scale", "multiply-native"), node("twin", "lab.split", "only"),
                             node("above", "lab.split", "only")},
                            {}, {{"twin", {100, 50}}, {"above", {110, 60}}}));
        QCOMPARE(scene.cards().size(), 3);
        QCOMPARE(scene.cards()[0].size, QSizeF(188, 79));
        QCOMPARE(scene.cards()[1].size, QSizeF(188, 100));
        QCOMPARE(scene.cards()[1].position, scene.cards()[0].position);
        QCOMPARE(scene.anchor(endpoint("twin", "low"), true), scene.anchor(endpoint("twin", "number"), true));
        QCOMPARE(scene.cardAt({120, 70}), QString("above"));
        QCOMPARE(scene.portAt({120, 113}, false), endpoint("twin", "number"));
        scene.move("twin", {400, 300});
        QCOMPARE(scene.cards()[0].position, QPointF(400, 300));
        QCOMPARE(scene.cards()[1].position, QPointF(400, 300));
    }

    void canvasSceneReadsStepTypesOnlyForAChangedGraph()
    {
        const WorkflowWorkspaceWidgetOptions options{opts()};
        CanvasScene scene{options.registry};
        Object workspace{placed({node("source", "number.source", "constant")}, {}, {{"source", {20, 20}}})};
        scene.update(workspace);
        const QString title{scene.cards().first().title};
        const auto notReadAgain{[&] { return scene.cards().first().title.isSharedWith(title); }};

        // A drag lasts until the next update, which shows the saved position again.
        scene.move("source", {70, 90});
        QCOMPARE(scene.anchor(endpoint("source", "number"), true), QPointF(258, 148.5));
        scene.update(workspace);
        QCOMPARE(scene.position("source"), QPointF(20, 20));
        workspace["positions"] = Object{{"source", Object{{"x", 5}, {"y", 6}}}};
        workspace["selection"] = "source";
        scene.update(workspace);
        QCOMPARE(scene.position("source"), QPointF(5, 6));
        QVERIFY(notReadAgain());
        workspace = QJsonDocument::fromJson(QJsonDocument(workspace).toJson()).object();
        scene.update(workspace);
        QVERIFY(notReadAgain());

        auto graph{workspace["graph"].toObject()};
        graph["nodes"] = Array{node("source", "number.scale", "multiply-native")};
        workspace["graph"] = graph;
        scene.update(workspace);
        QCOMPARE(scene.cards().first().title, QString("Scale number"));
        QCOMPARE(scene.cards().first().inputs, QStringList{"number"});
        scene.update({});
        QVERIFY(scene.cards().isEmpty());
    }

    void canvasUsesTheLatestWorkspaceSnapshot()
    {
        const WorkflowWorkspaceWidgetOptions options{opts()};
        Object workspace{placed({node("source", "number.source", "constant")}, {}, {{"source", {20, 20}}})};
        CanvasWidget graphCanvas{options.registry, workspace};
        QStringList chosen;
        graphCanvas.select = [&chosen](QString id) { chosen << id; };
        graphCanvas.setView = [](QPointF, double) {}; // a click beside the cards
        graphCanvas.resize(600, 400);
        graphCanvas.show();
        QTest::mouseClick(&graphCanvas, Qt::LeftButton, {}, {40, 40});
        workspace = placed({node("scale", "number.scale", "multiply-native")}, {}, {{"scale", {20, 20}}});
        graphCanvas.setWorkspace(workspace, true);
        QTest::mouseClick(&graphCanvas, Qt::LeftButton, {}, {40, 40});
        workspace["positions"] = Object{{"scale", Object{{"x", 300}, {"y", 200}}}};
        graphCanvas.setWorkspace(workspace, false);
        QTest::mouseClick(&graphCanvas, Qt::LeftButton, {}, {40, 40});
        QTest::mouseClick(&graphCanvas, Qt::LeftButton, {}, {320, 220});
        QCOMPARE(chosen, QStringList({"source", "scale", "scale"}));
    }

    void canvasRepaintsForTheMouseOnlyDuringAGesture()
    {
        struct PaintCounter final : QObject
        {
            int count{0};

            bool eventFilter(QObject*, QEvent* event) override
            {
                count += event->type() == QEvent::Paint;
                return false;
            }
        } paints;

        WorkflowWorkspaceWidget e{opts()};
        show(e);
        QWidget* c{canvas(e)};
        c->installEventFilter(&paints);
        const auto repaints{[&](QPoint from)
                            {
                                QCoreApplication::processEvents();
                                paints.count = 0;
                                for (int i{0}; i < 5; ++i)
                                    QTest::mouseMove(c, from + QPoint(4 * i, 3 * i));
                                QCoreApplication::processEvents();
                                return paints.count;
                            }};
        const QPoint empty{110, 125};
        const QPoint source{161, 71};
        QCOMPARE(repaints(empty), 0);
        QTest::mouseClick(c, Qt::LeftButton, {}, source); // armed: the wire waits for a click on an input
        QCOMPARE(repaints(source), 0);
        QTest::keyClick(c, Qt::Key_Escape);
        for (QPoint start : {source, QPoint(40, 38), empty}) // a wire, a card and the view
        {
            QTest::mousePress(c, Qt::LeftButton, {}, start);
            QVERIFY(repaints(start) > 0);
            QTest::keyClick(c, Qt::Key_Escape);
            QCOMPARE(repaints(start), 0);
            QTest::mouseRelease(c, Qt::LeftButton, {}, start);
        }
    }

    void wheelZoomFollowsItsDistance()
    {
        WorkflowWorkspaceWidget e{opts()};
        show(e);
        QWidget* c{canvas(e)};
        const auto scale{[&] { return e.workspace()["viewport"].toObject()["scale"].toDouble(); }};
        const auto isNear{[](double a, double b) { return qAbs(a - b) < 1e-9; }};
        const double start{scale()};
        const QPoint at{250, 140};
        wheel(c, at, {0, 120});
        QVERIFY(isNear(scale(), start * 1.12));
        wheel(c, at, {0, -120});
        QVERIFY(isNear(scale(), start));
        // The same distance zooms the same in one event or in many, but not every small one saves the workspace.
        QSignalSpy changes{&e, &WorkflowWorkspaceWidget::workspaceChanged};
        for (int i{0}; i < 24; ++i)
            wheel(c, at, {0, 5});
        QVERIFY2(isNear(scale(), start * 1.12), qPrintable(QString::number(scale())));
        QCOMPARE(changes.size(), 4);
        for (int i{0}; i < 24; ++i)
            wheel(c, at, {3, -5}); // slightly sideways
        QVERIFY2(isNear(scale(), start), qPrintable(QString::number(scale())));
        wheel(c, at, {0, 240});
        QVERIFY(isNear(scale(), start * 1.12 * 1.12));
    }

    void sidewaysScrollDoesNotZoom()
    {
        WorkflowWorkspaceWidget e{opts()};
        show(e);
        QWidget* c{canvas(e)};
        const QPoint at{250, 140};
        const Object shown{e.workspace()};
        QSignalSpy changes{&e, &WorkflowWorkspaceWidget::workspaceChanged};
        wheel(c, at, {120, 0});
        wheel(c, at, {-15, 0});
        wheel(c, at, {0, 0}); // a trackpad ends a scroll with an event without a distance
        QCOMPARE(e.workspace(), shown);
        QCOMPARE(changes.size(), 0);
    }

    void duplicateNodeIdsRefuseAmbiguousEditing_data()
    {
        QTest::addColumn<bool>("hasDistinctNode");
        QTest::newRow("duplicate-pair") << false;
        QTest::newRow("with-distinct-node") << true;
    }

    void duplicateNodeIdsRefuseAmbiguousEditing()
    {
        QFETCH(bool, hasDistinctNode);
        const QString file{profile()};
        WorkflowWorkspaceWidgetOptions options{opts(file)};
        Object graph{options.initialWorkflowData["graph"].toObject()};
        auto nodes = graph["nodes"].toArray();
        Object duplicate{nodes.last().toObject()};
        duplicate["params"] = Object{{"factor", 8}};
        nodes.append(duplicate);
        if (!hasDistinctNode)
        {
            nodes.removeFirst();
            graph["edges"] = Array{};
        }
        graph["nodes"] = nodes;
        options.initialWorkflowData["graph"] = graph;
        WorkflowWorkspaceWidget workspaceWidget{std::move(options)};
        show(workspaceWidget);
        QWidget* graphCanvas{canvas(workspaceWidget)};
        QTest::keyClick(graphCanvas, Qt::Key_Left);
        const Object before{workspaceWidget.project()};
        const Object saved{readFile(file)};
        const QString issue{"Node ID \"scale\" occurs more than once in this graph."};
        const auto unchanged{[&]
                             {
                                 QCOMPARE(banner(workspaceWidget), issue);
                                 QCOMPARE(workspaceWidget.project(), before);
                                 QCOMPARE(readFile(file), saved);
                                 QVERIFY(!button(workspaceWidget, "Undo")->isEnabled());
                             }};
        QSignalSpy diagnostics{&workspaceWidget, &WorkflowWorkspaceWidget::diagnostic};
        QTest::keyClick(graphCanvas, Qt::Key_Delete);
        unchanged();

        auto field{workspaceWidget.findChild<QLineEdit*>("param-factor")};
        QVERIFY(field);
        field->setText("11");
        field->setModified(true);
        QVERIFY(QMetaObject::invokeMethod(field, "editingFinished", Qt::DirectConnection));
        unchanged();

        QVERIFY(workspaceWidget.createComponent({"scale"}, "Ambiguous tool", {}).isEmpty());
        unchanged();
        QVERIFY(!workspaceWidget.expandInstance("scale"));
        unchanged();
        QCOMPARE(diagnostics.size(), 4);
        if (hasDistinctNode)
        {
            QComboBox* input{nullptr};
            for (QComboBox* choice : workspaceWidget.findChildren<QComboBox*>())
                if (choice->isVisible() && choice->accessibleName() == "number input")
                    input = choice;
            QVERIFY(input);
            emit input->activated(0);
            unchanged();
            QCOMPARE(diagnostics.size(), 5);
        }
        QVERIFY(!button(workspaceWidget, "Run pipeline")->isEnabled());
        QCOMPARE(workspaceOf(readProject(saved, false))["graph"].toObject(), graph);
    }

    void canvasEditsPreserveViewExtensions()
    {
        const QString file{profile()};
        WorkflowWorkspaceWidgetOptions options{opts(file)};
        options.initialWorkflowData = readFile(example("component.project.json"));
        const QString graphId{activeGraph(options.initialWorkflowData)};
        const qint64 extensionValue{9007199254740993LL};
        auto state{options.initialWorkflowData["workspace"].toObject()};
        auto views{state["graphs"].toObject()};
        auto view{views[graphId].toObject()};
        auto positions{view["positions"].toObject()};
        auto position{positions["tool"].toObject()};
        position["extension"] = extensionValue;
        positions["tool"] = position;
        auto viewport{view["viewport"].toObject()};
        viewport["extension"] = "viewport extension";
        view["positions"] = positions;
        view["viewport"] = viewport;
        view["extension"] = "graph view extension";
        views[graphId] = view;
        state["graphs"] = views;
        options.initialWorkflowData["workspace"] = state;
        WorkflowWorkspaceWidget workspaceWidget{options};
        show(workspaceWidget);
        const auto graphView{[&graphId](const Object& project)
                             { return project["workspace"].toObject()["graphs"].toObject()[graphId].toObject(); }};
        const auto verifyExtensions{
            [&graphView, extensionValue](const Object& project)
            {
                const Object saved{graphView(project)};
                QCOMPARE(saved["extension"].toString(), "graph view extension");
                QCOMPARE(saved["viewport"].toObject()["extension"].toString(), "viewport extension");
                QCOMPARE(saved["positions"].toObject()["tool"].toObject()["extension"].toInteger(), extensionValue);
            }};
        verifyExtensions(workspaceWidget.project());
        QWidget* graphCanvas{canvas(workspaceWidget)};
        drag(graphCanvas, {218, 37}, {248, 63});
        verifyExtensions(workspaceWidget.project());
        const Object moved{graphView(workspaceWidget.project())["positions"].toObject()["tool"].toObject()};
        QVERIFY(moved["x"] != position["x"]);
        QVERIFY(moved["y"] != position["y"]);
        workspaceWidget.undo();
        QCOMPARE(graphView(workspaceWidget.project())["positions"].toObject()["tool"].toObject(), position);
        workspaceWidget.redo();
        QCOMPARE(graphView(workspaceWidget.project())["positions"].toObject()["tool"].toObject(), moved);

        QTest::keyClick(graphCanvas, Qt::Key_Left);
        verifyExtensions(workspaceWidget.project());
        QCOMPARE(graphView(workspaceWidget.project())["viewport"].toObject()["x"].toDouble(),
                 viewport["x"].toDouble() + 45);
        verifyExtensions(readFile(file));
        const QString explicitSave{profile()};
        writeFile(explicitSave, workspaceWidget.project());
        verifyExtensions(readProject(readFile(explicitSave)));
        WorkflowWorkspaceWidget reopened{opts(file)};
        QCOMPARE(reopened.project(), workspaceWidget.project());
        verifyExtensions(reopened.project());
        QTest::keyClick(graphCanvas, Qt::Key_Delete);
        QVERIFY(!graphView(workspaceWidget.project())["positions"].toObject().contains("tool"));
    }

    void embeddedControlsFollowHostTheme()
    {
        QWidget host;
        QFont hostFont{host.font()};
        hostFont.setPointSize(12);
        host.setFont(hostFont);
        auto* viewer{new QLabel("Host viewer")};
        WorkflowWorkspaceWidgetOptions options{opts()};
        options.viewer = viewer;
        WorkflowWorkspaceWidget workspaceWidget{options, &host};
        auto* mode{workspaceWidget.findChild<QComboBox*>("modeSelector")};
        auto* run{workspaceWidget.findChild<QPushButton*>("run")};
        auto* graph{workspaceWidget.findChild<QPushButton*>("graphButton")};
        auto* useResult{workspaceWidget.findChild<QLabel*>("useResult")};
        QVERIFY(mode && run && graph && useResult);
        QVERIFY(workspaceWidget.isAncestorOf(viewer));
        const QList<QWidget*> controls{mode, run, viewer, graph, useResult};
        for (QWidget* control : controls)
        {
            QCOMPARE(control->style(), QApplication::style());
            QCOMPARE(control->font().pointSize(), 12);
        }

        QPalette hostPalette{host.palette()};
        hostPalette.setColor(QPalette::Window, QColor("#223344"));
        hostPalette.setColor(QPalette::WindowText, QColor("#f4f6f7"));
        host.setPalette(hostPalette);
        hostFont.setPointSize(16);
        host.setFont(hostFont);
        for (QWidget* control : controls)
        {
            QCOMPARE(control->font().pointSize(), 16);
            QCOMPARE(control->palette().color(QPalette::Window), hostPalette.color(QPalette::Window));
            QCOMPARE(control->palette().color(QPalette::WindowText), hostPalette.color(QPalette::WindowText));
        }
        show(workspaceWidget);
        QWidget* graphCanvas{canvas(workspaceWidget)};
        QVERIFY(graphCanvas);
        QVERIFY(painted(graphCanvas, {35, 155},
                        [&hostPalette](QColor pixel) { return pixel == hostPalette.color(QPalette::Window); }));
        QVERIFY(workspaceWidget.styleSheet().isEmpty());
        for (QWidget* widget : workspaceWidget.findChildren<QWidget*>())
            QVERIFY2(widget->styleSheet().isEmpty(), widget->metaObject()->className());
    }

    void canvasCompletesOnlyItsOwnWireDuringReplacement()
    {
        WorkflowWorkspaceWidgetOptions options{opts()};
        auto graph{options.initialWorkflowData["graph"].toObject()};
        graph["edges"] = Array{};
        options.initialWorkflowData["graph"] = graph;
        Object replacement{options.initialWorkflowData};
        graph["id"] = "replacement";
        replacement["graph"] = graph;
        WorkflowWorkspaceWidget workspaceWidget{std::move(options)};
        show(workspaceWidget);
        QWidget* graphCanvas{canvas(workspaceWidget)};
        const QPoint source{161, 71};
        const QPoint input{190, 71};
        int replacements{0};
        connect(
            &workspaceWidget, &WorkflowWorkspaceWidget::workspaceChanged, this,
            [&]
            {
                if (replacements || workspaceWidget.activeGraph()["edges"].toArray().isEmpty())
                    return;
                ++replacements;
                QVERIFY(workspaceWidget.loadDocument(replacement));
                QTest::mouseClick(graphCanvas, Qt::LeftButton, {}, source);
            },
            Qt::DirectConnection);
        QTest::mouseClick(graphCanvas, Qt::LeftButton, {}, source);
        QTest::mouseClick(graphCanvas, Qt::LeftButton, {}, input);
        QCOMPARE(replacements, 1);
        QCOMPARE(workspaceWidget.activeGraph()["id"].toString(), "replacement");
        QVERIFY(workspaceWidget.activeGraph()["edges"].toArray().isEmpty());
        QTest::mouseClick(graphCanvas, Qt::LeftButton, {}, input);
        QCOMPARE(workspaceWidget.activeGraph()["edges"].toArray(), Array{wire("source", "number", "scale")});
    }

    void canvasKeysActOnTheFocusedPart_data()
    {
        QTest::addColumn<int>("key");
        QTest::addColumn<Qt::KeyboardModifiers>("modifiers");
        QTest::newRow("space") << int(Qt::Key_Space) << Qt::KeyboardModifiers{};
        QTest::newRow("return") << int(Qt::Key_Return) << Qt::KeyboardModifiers{};
        QTest::newRow("number pad") << int(Qt::Key_Enter) << Qt::KeyboardModifiers{Qt::KeypadModifier};
    }

    void canvasKeysActOnTheFocusedPart()
    {
        QFETCH(int, key);
        QFETCH(Qt::KeyboardModifiers, modifiers);
        WorkflowWorkspaceWidgetOptions o{opts()};
        o.initialWorkflowData = Object{
            {"workspaceVersion", 1},
            {"graph",
             graphOf("pair",
                     {node("source", "number.source", "constant"), node("a", "number.scale", "multiply-native")}, {})},
            {"selection", "a"}};
        WorkflowWorkspaceWidget e{o};
        show(e);
        QWidget* c{canvas(e)};
        c->setFocus();
        // Tab goes over the source card, its output, the card of a and its input.
        QTest::keyClick(c, Qt::Key_Tab);
        QTest::keyClick(c, Qt::Key(key), modifiers);
        QCOMPARE(e.workspace()["selection"].toString(), "source");
        QTest::keyClick(c, Qt::Key_Tab);
        QTest::keyClick(c, Qt::Key(key), modifiers);
        QCOMPARE(banner(e), "Choose a compatible input.");
        QTest::keyClick(c, Qt::Key_Tab);
        QTest::keyClick(c, Qt::Key_Tab);
        QTest::keyClick(c, Qt::Key(key), modifiers);
        QCOMPARE(e.activeGraph()["edges"].toArray(), Array{wire("source", "number", "a")});
    }

    void canvasActivationWithoutFocusedPartKeepsSelection_data()
    {
        QTest::addColumn<int>("key");
        QTest::newRow("space") << int(Qt::Key_Space);
        QTest::newRow("return") << int(Qt::Key_Return);
    }

    void canvasActivationWithoutFocusedPartKeepsSelection()
    {
        QFETCH(int, key);
        WorkflowWorkspaceWidget e{opts()};
        show(e);
        QVERIFY(e.selectNode("source"));
        QWidget* c{canvas(e)};
        c->setFocus();
        QTest::keyClick(c, Qt::Key_Tab);
        QVERIFY(!c->accessibleDescription().isEmpty());

        QTest::mouseClick(c, Qt::LeftButton, {}, c->rect().center());
        QVERIFY(c->hasFocus());
        QVERIFY(c->accessibleDescription().isEmpty());
        QCOMPARE(e.workspace()["selection"].toString(), "source");
        QTest::keyClick(c, Qt::Key(key));
        QCOMPARE(e.workspace()["selection"].toString(), "source");
    }

    void canvasDescribesTheFocusedPart()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        o.initialWorkflowData =
            Object{{"workspaceVersion", 1},
                   {"graph", graphOf("pair",
                                     {node("source", "number.source", "constant", {{"value", 7}}),
                                      node("scale", "number.scale", "multiply-native", {{"factor", 3}})},
                                     {wire("source", "number", "scale")})},
                   {"selection", "source"}};
        WorkflowWorkspaceWidget e{o};
        show(e);
        QWidget* c{canvas(e)};
        const auto usual{QAccessible::installUpdateHandler(recordAccessibility)};
        const auto restore{qScopeGuard([&] { QAccessible::installUpdateHandler(usual); })};
        c->setFocus();
        described.clear();
        announced.clear();
        QCOMPARE(c->accessibleName(), "Graph canvas");
        QCOMPARE(c->accessibleDescription(), "");
        const QStringList parts{"Number source, Constant value", "Output: number, Number source",
                                "Scale number, Native", "Input: number, Scale number", "Output: number, Scale number"};
        for (const QString& part : parts)
        {
            QTest::keyClick(c, Qt::Key_Tab);
            QCOMPARE(c->accessibleDescription(), part);
        }
        QCOMPARE(described, parts);
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        QCOMPARE(announced, parts);
#endif
        QTest::keyClick(c, Qt::Key_Backtab);
        QTest::keyClick(c, Qt::Key_Backtab);
        QCOMPARE(c->accessibleDescription(), "Scale number, Native");

        // The result of a run belongs to the card, and an edit takes it away again.
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QCOMPARE(c->accessibleDescription(), "Scale number, Native, complete");
        QCOMPARE(described.last(), "Scale number, Native, complete");
        QTest::keyClick(c, Qt::Key_Tab);
        QCOMPARE(c->accessibleDescription(), "Input: number, Scale number");
        QTest::keyClick(c, Qt::Key_Backtab);
        setParam(e, "value", "8");
        QVERIFY(e.lastRun().isEmpty());
        QCOMPARE(c->accessibleDescription(), "");
        c->setFocus();
        QTest::keyClick(c, Qt::Key_Tab);
        QCOMPARE(c->accessibleDescription(), "Number source, Constant value");

        // Nothing is described once no part has the keyboard focus.
        QTest::mouseClick(c, Qt::LeftButton, {}, c->rect().center());
        QCOMPARE(c->accessibleDescription(), "");
        QTest::keyClick(c, Qt::Key_Tab);
        QVERIFY(e.loadDocument(sourceGraph("other", 1)));
        QCOMPARE(c->accessibleDescription(), "");
        QTest::keyClick(c, Qt::Key_Tab);
        QCOMPARE(c->accessibleDescription(), "Number source, Constant value");
        c->clearFocus();
        QCOMPARE(c->accessibleDescription(), "");
    }

    void canvasDescribesEqualTitlesWithTheirIds()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        o.initialWorkflowData = Object{{"workspaceVersion", 1},
                                       {"graph", graphOf("pair",
                                                         {node("source", "number.source", "constant"),
                                                          node("scale", "number.scale", "multiply-native"),
                                                          node("spare", "number.scale", "multiply-python")},
                                                         {})},
                                       {"selection", "spare"}};
        WorkflowWorkspaceWidget e{o};
        show(e);
        QWidget* c{canvas(e)};
        c->setFocus();
        const auto tab{[&]
                       {
                           QTest::keyClick(c, Qt::Key_Tab);
                           return c->accessibleDescription();
                       }};
        QCOMPARE(tab(), "Number source, Constant value");
        QCOMPARE(tab(), "Output: number, Number source");
        QCOMPARE(tab(), "Scale number (scale), Native");
        QCOMPARE(tab(), "Input: number, Scale number (scale)");
        QCOMPARE(tab(), "Output: number, Scale number (scale)");
        QCOMPARE(tab(), "Scale number (spare), Python");
        QCOMPARE(tab(), "Input: number, Scale number (spare)");
        QCOMPARE(tab(), "Output: number, Scale number (spare)");

        // The ID goes when the other card does.
        for (int i{0}; i < 5; ++i)
            QTest::keyClick(c, Qt::Key_Backtab);
        QTest::keyClick(c, Qt::Key_Delete); // removes the selected node, not the one in focus
        QCOMPARE(e.activeGraph()["nodes"].toArray().size(), 2);
        QCOMPARE(c->accessibleDescription(), "Scale number, Native");
        e.undo();
        QCOMPARE(c->accessibleDescription(), "Scale number (scale), Native");
    }

    void portNamesShareTheirRow_data()
    {
        QTest::addColumn<QString>("input");
        QTest::addColumn<QString>("output");
        QTest::newRow("short") << "in"
                               << "out";
        QTest::newRow("two long names") << "reference_image_of_the_left_camera"
                                        << "differences_to_the_reference_image";
        QTest::newRow("long input") << "reference_image_of_the_left_camera"
                                    << "out";
        QTest::newRow("long output") << "in"
                                     << "differences_to_the_reference_image";
        QTest::newRow("only an input") << "reference_image_of_the_left_camera"
                                       << "";
        QTest::newRow("only an output") << ""
                                        << "differences_to_the_reference_image";
    }

    void portNamesShareTheirRow()
    {
        QFETCH(QString, input);
        QFETCH(QString, output);
        // Only the names of the first row differ from card to card: each alone, then both together.
        const auto step{[](const QString& id, const QString& in, const QString& out)
                        {
                            Step step{numberStep(id, id, {}, {{"only", {}, {}, [](const Invocation&) { return 1; }}})};
                            step.outputs.clear();
                            if (!in.isEmpty())
                                step.inputs = {{in, "number@1"}};
                            if (!out.isEmpty())
                                step.outputs = {{out, "number@1"}};
                            return step;
                        }};
        Registry registry;
        registry.add(step("test.input", input, {}));
        registry.add(step("test.output", {}, output));
        registry.add(step("test.both", input, output));
        CanvasWidget c{registry, placed({node("input", "test.input", "only"), node("output", "test.output", "only"),
                                         node("both", "test.both", "only")},
                                        {}, {{"input", {0, 0}}, {"output", {200, 0}}, {"both", {400, 0}}})};
        c.resize(600, 90);
        // The first row of ports, without the dots on both edges of the card.
        const auto row{[&](int card) { return inkInRow(&c, QRect(200 * card + 6, 50, 176, 18)); }};
        const QList<bool> alone[2]{row(0), row(1)};
        const QList<bool> both{row(2)};
        if (input.isEmpty() || output.isEmpty())
        {
            // A name without a neighbour may use all of the row.
            const Ink name{measure(both)};
            QCOMPARE(both, input.isEmpty() ? alone[1] : alone[0]);
            QVERIFY2(name.last - name.first > 150, qPrintable(QString::number(name.last - name.first)));
            return;
        }
        // The names stay apart by more than the space between two letters.
        QVERIFY2(measure(both).widestGap >= 6, qPrintable(QString::number(measure(both).widestGap)));
        const auto same{[&](const QList<bool>& single, bool left)
                        {
                            const Ink name{measure(single)};
                            const qsizetype count{name.last - name.first + 1};
                            const qsizetype from{left ? name.first : name.last - count + 1};
                            return both.mid(from, count) == single.mid(from, count);
                        }};
        const bool longInput{input.size() > 20};
        const bool longOutput{output.size() > 20};
        QCOMPARE(same(alone[0], true), !longInput);
        QCOMPARE(same(alone[1], false), !longOutput);
        // Two long names get half of the row each.
        if (longInput && longOutput)
            for (qsizetype x{0}; x < both.size(); ++x)
                QVERIFY2(!both[x] || qAbs(x - both.size() / 2) >= 3, qPrintable(QString::number(x)));
        // One long name gets all that the short one leaves.
        else if (longInput || longOutput)
            QVERIFY2(measure(both).widestGap < 20, qPrintable(QString::number(measure(both).widestGap)));
    }

    void statusLinesStandOutOnEveryLightCard_data()
    {
        QTest::addColumn<QColor>("card");
        for (const char* card : {"#ffffff", "#f9f9f9", "#e0e0e0", "#c0c0c0", "#a8b4c0", "#909090", "#808080"})
            QTest::newRow(card) << QColor(card);
    }

    void statusLinesStandOutOnEveryLightCard()
    {
        QFETCH(QColor, card);
        const WorkflowWorkspaceWidgetOptions options{opts()};
        CanvasWidget c{options.registry,
                       placed({node("done", "number.source", "constant"), node("skipped", "number.source", "constant"),
                               node("failed", "number.source", "constant")},
                              {}, {{"done", {10, 10}}, {"skipped", {210, 10}}, {"failed", {410, 10}}})};
        c.resize(610, 100);
        QPalette colors{c.palette()};
        colors.setColor(QPalette::Base, card);
        c.setPalette(colors);
        c.setReports({{"done", Object{{"status", "complete"}}},
                      {"skipped", Object{{"status", "skipped"}}},
                      {"failed", Object{{"status", "failed"}}}});
        const QImage image{c.grab().toImage()};
        const auto line{[&](int index)
                        {
                            // The upper half of the line. Its lower half lies on the outline of the card.
                            const double ratio{image.devicePixelRatio()};
                            return image.pixelColor(qRound((104 + 200 * index) * ratio), qRound(87 * ratio));
                        }};
        const QColor done{line(0)};
        const QColor skipped{line(1)};
        const QColor failed{line(2)};
        const QString seen{QString("%1 %2 %3").arg(done.name(), skipped.name(), failed.name())};
        if (qGray(card.rgb()) > 240) // the colors for almost white cards
            QCOMPARE(seen, "#14804a #87929a #641908");
        for (const QColor& color : {done, skipped, failed})
            QVERIFY2(contrast(color, card) >= 3, qPrintable(QString("%1: %2").arg(seen).arg(contrast(color, card))));
        // Green, grey and red stay apart.
        QVERIFY2(done.green() > 1.6 * qMax(done.red(), done.blue()), qPrintable(seen));
        QVERIFY2(failed.red() > 3 * qMax(failed.green(), failed.blue()), qPrintable(seen));
        QVERIFY2(skipped.blue() > skipped.red() && skipped.blue() < 1.3 * skipped.red(), qPrintable(seen));
    }

    void everyStatusHasItsLineColor()
    {
        const WorkflowWorkspaceWidgetOptions options{opts()};
        CanvasWidget c{options.registry, placed({node("step", "number.source", "constant")}, {}, {{"step", {10, 10}}})};
        c.resize(210, 100);
        QPalette colors{c.palette()};
        colors.setColor(QPalette::Base, Qt::white);
        c.setPalette(colors);
        // The report can gain texts. An unknown one looks like a finished step, and so does an empty one.
        const QMap<QString, QStringList> statuses{
            {"#14804a", {"waiting", "ready", "running", "reused", "complete", "unknown", ""}},
            {"#641908", {"failed"}},
            {"#87929a", {"skipped", "cancelled"}}};
        for (const QString& color : statuses.keys())
            for (const QString& status : statuses[color])
            {
                c.setReports({{"step", Object{{"status", status}}}});
                const QImage image{c.grab().toImage()};
                const double ratio{image.devicePixelRatio()};
                const QString seen{image.pixelColor(qRound(104 * ratio), qRound(87 * ratio)).name()};
                QVERIFY2(seen == color, qPrintable(QString("%1: %2").arg(status, seen)));
            }
    }
};

static const TestArea<CanvasTests> area{"canvas"};
#include "canvas.moc"
