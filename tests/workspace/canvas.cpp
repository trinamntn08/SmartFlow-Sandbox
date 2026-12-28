#include "support.h"
#include "../../src/workspace/ui/canvasScene.h"
#include "../../src/workspace/ui/canvasWidget.h"
#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <smartflow/project.h>
#include <smartflow/workspaceData.h>
#include <QScopeGuard>
#include <QtWidgets>

using namespace smartflow;

/// @brief Cards, ports, wires and gestures on the canvas.
class CanvasTests final : public WorkspaceTest
{
    Q_OBJECT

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
        const QString issue{"Step ID \"scale\" occurs more than once in this graph."};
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
};

static const TestArea<CanvasTests> area{"canvas"};
#include "canvas.moc"
