#include "support.h"
#include "../../src/workspace/ui/workspaceUsePanel.h"
#include "../../src/workspace/workspaceState.h"
#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <smartflow/project.h>
#include <smartflow/workspaceData.h>
#include <QtWidgets>
#include <memory>

using namespace smartflow;

/// @brief The Use panel: its controls, output and drafts.
class UseModeTests final : public WorkspaceTest
{
    Q_OBJECT

  private slots:

    void useModeControlsAndRecovery()
    {
        const QString file{profile()};
        WorkflowWorkspaceWidgetOptions o{opts(file)};
        o.initialWorkflowData = readFile(example("component.project.json"));
        o.initialWorkflowData = withViewValue(o.initialWorkflowData, "use", Object{{"future", "retained"}});
        WorkflowWorkspaceWidget e{o};
        show(e);
        QComboBox* mode{e.findChild<QComboBox*>("modeSelector")};
        QWidget* panel{e.findChild<QWidget*>("usePanel")};
        QLabel* result{e.findChild<QLabel*>("useResult")};
        QLabel* progress{e.findChild<QLabel*>("useProgress")};
        QPushButton* run{e.findChild<QPushButton*>("run")};
        QPushButton* undo{e.findChild<QPushButton*>("useUndo")};
        QPushButton* redo{e.findChild<QPushButton*>("useRedo")};
        QVERIFY(mode && panel && result && progress && run && undo && redo);
        QVERIFY(!e.useMode() && !panel->isVisible());
        const Object graph{e.activeGraph()};
        const QJsonValue layout{e.workspace()["panels"]};
        QSignalSpy modes{&e, &WorkflowWorkspaceWidget::useModeChanged};
        QSignalSpy projects{&e, &WorkflowWorkspaceWidget::projectChanged};
        QSignalSpy workspaceChanges{&e, &WorkflowWorkspaceWidget::workspaceChanged};
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        mode->setFocus();
        QTest::keyClick(mode, Qt::Key_End);
        QVERIFY(e.useMode() && panel->isVisible());
        QCOMPARE(modes.size(), 1);
        QCOMPARE(projects.size(), 1);
        QCOMPARE(workspaceChanges.size(), 0);
        QCOMPARE(e.activeGraph(), graph);
        QCOMPARE(e.workspace()["panels"], layout);
        QVERIFY(!canvas(e)->isVisible());
        QVERIFY(!e.findChild<QMenu*>("componentsMenu")->menuAction()->isVisible());
        QVERIFY(e.findChild<QPushButton*>("graphButton")->isVisible());
        QVERIFY(!entry(e.findChild<QMenu*>("graphMenu"), "New graph…")->isVisible());
        QVERIFY(e.findChild<QLabel*>("resultValue")->isVisible());
        QCOMPARE(result->text(), "Run the pipeline to view its output");
        QCOMPARE(progress->text(), "Not run yet");
        QComboBox* tool{e.findChild<QComboBox*>("useTool")};
        QComboBox* output{e.findChild<QComboBox*>("useOutput")};
        QCOMPARE(tool->currentData().toString(), "tool");
        QCOMPARE(output->currentData().toString(), "number");
        QLineEdit* field{useField(e, "first-factor")};
        QVERIFY(field);
        QTRY_VERIFY(field->isVisible());
        QVERIFY(field->accessibleName().contains("first-factor"));
        tool->setFocus();
        QTest::keyClick(tool, Qt::Key_Tab);
        QCOMPARE(QApplication::focusWidget(), field);
        // Each tab stop of the panel says what it is.
        for (const QWidget* stop : tabStops(e))
            if (panel->isAncestorOf(stop))
                QVERIFY2(!stop->accessibleName().isEmpty() || !stop->property("text").toString().isEmpty(),
                         qPrintable(stop->objectName()));
        field->selectAll();
        QTest::keyClicks(field, "invalid");
        QTest::keyClick(field, Qt::Key_Return);
        QCOMPARE(e.activeGraph(), graph);
        QVERIFY(shows(e, "Enter a number."));
        field->selectAll();
        QTest::keyClicks(field, "4");
        QTest::keyClick(field, Qt::Key_Return);
        QCOMPARE(findNode(e.activeGraph(), "tool")["params"].toObject()["first-factor"].toInt(), 4);
        QVERIFY(undo->isEnabled());
        QTest::mouseClick(run, Qt::LeftButton);
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QCOMPARE(result->text(), "56");
        QVERIFY(progress->text().contains("3/3 steps"));
        QVERIFY(progress->text().contains("complete"));
        undo->click();
        QCOMPARE(e.activeGraph(), graph);
        QCOMPARE(useField(e, "first-factor")->text(), "3");
        QCOMPARE(result->text(), "Run the pipeline to view its output");
        QVERIFY(redo->isEnabled());
        redo->click();
        QCOMPARE(useField(e, "first-factor")->text(), "4");
        const Object edited{e.activeGraph()};
        e.setUseMode(false);
        QVERIFY(canvas(e)->isVisible());
        QCOMPARE(e.workspace()["panels"], layout);
        e.setUseMode(true);
        QCOMPARE(e.activeGraph(), edited);
        QCOMPARE(viewValue(e.project(), "use").toObject().value("future").toString(), "retained");
        Object saved{e.project()};
        WorkflowWorkspaceWidget reopened{opts(file)};
        show(reopened);
        QVERIFY(reopened.useMode());
        QCOMPARE(reopened.project(), saved);
        QCOMPARE(useField(reopened, "first-factor")->text(), "4");
        // Use mode in a bare graph has a useful empty state and keeps Build reachable.
        QVERIFY(reopened.loadDocument(sourceGraph("empty-use", 7)));
        QVERIFY(reopened.useMode());
        QVERIFY(reopened.findChild<QLabel*>("useEmpty")->isVisible());
        QVERIFY(!reopened.findChild<QWidget*>("useScroll")->isVisible());
        reopened.setUseMode(false);
        QVERIFY(canvas(reopened)->isVisible());
    }

    void useModeToolsAndOutputs()
    {
        WorkflowWorkspaceWidgetOptions o{lab()};
        const Object body{graphOf(
            "body", {node("source", "number.source", "constant", {{"value", 7}}), node("split", "lab.split", "only")},
            {wire("source", "number", "split")})};
        const Object definition{{"componentVersion", 1},
                                {"id", "split-tool"},
                                {"version", 1},
                                {"title", "Around a number"},
                                {"graph", body},
                                {"inputs", Array{}},
                                {"outputs", Array{Object{{"id", "low"}, {"node", "split"}, {"port", "low"}},
                                                  Object{{"id", "high"}, {"node", "split"}, {"port", "high"}}}},
                                {"controls", Array{Object{{"id", "value"}, {"node", "source"}, {"param", "value"}}}}};
        o.initialWorkflowData =
            graphOf("tools", {instanceNode(definition, "a"), instanceNode(definition, "b", {{"value", 20}})}, {});
        WorkflowWorkspaceWidget e{o};
        show(e);
        e.setUseMode(true);
        QComboBox* tools{e.findChild<QComboBox*>("useTool")};
        QComboBox* outputs{e.findChild<QComboBox*>("useOutput")};
        QLabel* result{e.findChild<QLabel*>("useResult")};
        QCOMPARE(tools->count(), 2);
        QCOMPARE(outputs->count(), 2);
        QCOMPARE(outputs->currentData().toString(), "low");
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        QSignalSpy workspaceChanges{&e, &WorkflowWorkspaceWidget::workspaceChanged};
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QCOMPARE(result->text(), "6");
        const Object run{e.lastRun()};
        outputs->setCurrentIndex(1);
        QCOMPARE(result->text(), "8");
        tools->setCurrentIndex(1);
        QCOMPARE(result->text(), "21");
        QCOMPARE(useField(e, "value")->text(), "20");
        QCOMPARE(e.lastRun(), run);
        QCOMPARE(workspaceChanges.size(), 0);
        auto saved{viewValue(e.project(), "use").toObject()};
        QCOMPARE(saved.value("tool").toString(), "b");
        QCOMPARE(saved.value("output").toString(), "high");
        WorkflowWorkspaceWidget reopened{o};
        show(reopened);
        QVERIFY(reopened.loadDocument(e.project()));
        QVERIFY(reopened.useMode());
        QCOMPARE(reopened.findChild<QComboBox*>("useTool")->currentData().toString(), "b");
        QCOMPARE(reopened.findChild<QComboBox*>("useOutput")->currentData().toString(), "high");
    }

    void useModePreviews()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        const auto stream{[this](const Invocation& c) -> QJsonValue
                          {
                              c.publish(Object{{"low", 6}, {"high", 8}});
                              c.progress(.5);
                              while (held && !c.cancelled())
                                  QThread::msleep(2);
                              return Object{{"low", 5}, {"high", 9}};
                          }};
        Step step{numberStep("lab.stream-split", "Streaming pair", {}, {{"only", {}, {}, stream}})};
        step.outputs = {{"low", "number@1"}, {"high", "number@1"}};
        o.registry.add(step);
        const Object definition{{"componentVersion", 1},
                                {"id", "stream-tool"},
                                {"version", 1},
                                {"title", "Streaming tool"},
                                {"graph", graphOf("body", {node("stream", "lab.stream-split", "only")}, {})},
                                {"inputs", Array{}},
                                {"outputs", Array{Object{{"id", "low"}, {"node", "stream"}, {"port", "low"}},
                                                  Object{{"id", "high"}, {"node", "stream"}, {"port", "high"}}}},
                                {"controls", Array{}}};
        o.initialWorkflowData = graphOf("stream-tools", {instanceNode(definition, "tool")}, {});
        WorkflowWorkspaceWidget e{o};
        show(e);
        e.setUseMode(true);
        QComboBox* outputs{e.findChild<QComboBox*>("useOutput")};
        QLabel* result{e.findChild<QLabel*>("useResult")};
        outputs->setCurrentIndex(1);
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        held = true;
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(result->text(), "Preview 8", 5000);
        outputs->setCurrentIndex(0);
        QCOMPARE(result->text(), "Preview 6");
        held = false;
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QCOMPARE(result->text(), "5");
        outputs->setCurrentIndex(1);
        QCOMPARE(result->text(), "9");
    }

    void useModeFollowsTheControlsOfItsTool()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        const Object project{readProject(readFile(example("component.project.json")))};
        o.initialWorkflowData = project;
        WorkflowWorkspaceWidget e{o};
        show(e);
        Object graph{e.activeGraph()};
        auto nodes = graph["nodes"].toArray();
        auto tool{nodes[1].toObject()};
        auto definition{tool["component"].toObject()};
        definition["version"] = 2;
        definition["controls"] = Array{definition["controls"].toArray().first()};
        QVERIFY(e.addComponent(definition));
        tool["component"] = definition;
        tool["algorithm"] = ref(definition["id"].toString(), 2);
        nodes[1] = tool;
        graph["nodes"] = nodes;
        e.setUseMode(true);
        const QPointer<QLineEdit> kept{useField(e, "first-factor")};
        QVERIFY(kept && useField(e, "second-factor"));
        // A saved value leaves the fields in place.
        kept->setFocus();
        kept->selectAll();
        QTest::keyClicks(kept, "8");
        QTest::keyClick(kept, Qt::Key_Return);
        QCOMPARE(findNode(e.activeGraph(), "tool")["params"].toObject()["first-factor"].toInt(), 8);
        QCOMPARE(useField(e, "first-factor"), kept.data());
        // Undo and redo between two definitions of the same tool show the controls of each.
        QVERIFY(e.loadDocument(graph));
        QVERIFY(e.useMode());
        QVERIFY(useField(e, "first-factor") && !useField(e, "second-factor"));
        e.undo();
        QVERIFY(useField(e, "first-factor") && useField(e, "second-factor"));
        e.redo();
        QVERIFY(useField(e, "first-factor") && !useField(e, "second-factor"));
    }

    void useModeDraftLifetime()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        const Object first{readProject(readFile(example("component.project.json")))};
        auto second{workspaceOf(first).value("graph").toObject()};
        second["id"] = "second";
        auto nodes = second["nodes"].toArray();
        auto tool{nodes[1].toObject()};
        tool["params"] = Object{{"first-factor", 5}, {"second-factor", 2}};
        nodes[1] = tool;
        second["nodes"] = nodes;
        Object project{withGraph(first, second)};
        project = withViewValue(project, "use", Object{{"mode", "use"}}, "component-demo");
        project = withViewValue(project, "use", Object{{"mode", "use"}}, "second");
        o.initialWorkflowData = withActiveGraph(project, "component-demo");
        WorkflowWorkspaceWidget e{o};
        show(e);
        QVERIFY(e.useMode());
        QLineEdit* draft{useField(e, "first-factor")};
        draft->setFocus();
        draft->selectAll();
        QTest::keyClicks(draft, "99");
        QVERIFY(draft->isModified());
        QVERIFY(!e.loadDocument(Object{{"projectVersion", 3}}));
        QCOMPARE(useField(e, "first-factor"), draft);
        QCOMPARE(draft->text(), "99");
        QVERIFY(draft->isModified());
        QVERIFY(e.setActiveGraph("second"));
        QCOMPARE(useField(e, "first-factor")->text(), "5");
        QCOMPARE(findNode(e.activeGraph(), "tool")["params"].toObject()["first-factor"].toInt(), 5);
        QVERIFY(!findNode(workspaceOf(e.project(), "component-demo")["graph"].toObject(), "tool")["params"]
                     .toObject()
                     .contains("first-factor"));
        draft = useField(e, "first-factor");
        draft->setFocus();
        draft->selectAll();
        QTest::keyClicks(draft, "88");
        // A replacement project can have exactly the same graph and tool IDs and parameter schema.
        QVERIFY(e.loadDocument(project));
        QCOMPARE(useField(e, "first-factor")->text(), "5");
        QCOMPARE(e.activeGraph(), second);
        // The same lifetime guard applies when the active graph is replaced by a bare graph.
        draft = useField(e, "first-factor");
        draft->setFocus();
        draft->selectAll();
        QTest::keyClicks(draft, "77");
        QVERIFY(e.loadDocument(second));
        QCOMPARE(useField(e, "first-factor")->text(), "5");
        QCOMPARE(e.activeGraph(), second);
        auto last{std::make_unique<WorkflowWorkspaceWidget>(o)};
        show(*last);
        draft = useField(*last, "first-factor");
        draft->setFocus();
        draft->selectAll();
        QTest::keyClicks(draft, "66");
        last.reset();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }

    void useModeFailuresAndCancellation()
    {
        WorkflowWorkspaceWidgetOptions o{lab()};
        const Object body{graphOf("body",
                                  {node("source", "number.source", "constant", {{"value", 7}}),
                                   node("slow", "lab.slow", "only", {{"factor", 3}})},
                                  {wire("source", "number", "slow")})};
        Object definition{{"componentVersion", 1},
                          {"id", "slow-tool"},
                          {"version", 1},
                          {"title", "Slow tool"},
                          {"graph", body},
                          {"inputs", Array{}},
                          {"outputs", Array{Object{{"id", "number"}, {"node", "slow"}, {"port", "number"}}}},
                          {"controls", Array{}}};
        o.initialWorkflowData = graphOf("use-slow", {instanceNode(definition, "tool")}, {});
        WorkflowWorkspaceWidget e{o};
        show(e);
        e.setUseMode(true);
        QLabel* result{e.findChild<QLabel*>("useResult")};
        QLabel* progress{e.findChild<QLabel*>("useProgress")};
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        held = true;
        e.start();
        QVERIFY(reaches(e, "tool.slow", "running"));
        QVERIFY(progress->text().contains("running"));
        QVERIFY(result->text().contains("Running"));
        e.cancel();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        held = false;
        QVERIFY(result->text().contains("cancelled"));
        QVERIFY(progress->text().contains("cancelled"));
        definition["graph"] = graphOf("body", {node("slow", "lab.flaky", "only")}, {});
        QVERIFY(e.loadDocument(graphOf("use-failure", {instanceNode(definition, "tool")}, {})));
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 2, 5000);
        QVERIFY(result->text().contains("deliberate native failure"));
        QVERIFY(result->property("problem").toBool());
        QVERIFY(progress->text().contains("failed"));
        definition["graph"] = graphOf("body", {node("slow", "unavailable", "only")}, {});
        QVERIFY(e.loadDocument(graphOf("use-invalid", {instanceNode(definition, "tool")}, {})));
        QVERIFY(e.findChild<QLabel*>("useIssue")->isVisible());
        QVERIFY(e.findChild<QLabel*>("useIssue")->text().contains("missing step type"));
        QVERIFY(!e.findChild<QPushButton*>("run")->isEnabled());
    }

    void aRunWithoutTheOutput_data()
    {
        QTest::addColumn<QString>("phase");
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("progress");
        const QString noRun{"Run the pipeline to view its output"};
        QTest::newRow("no run") << "" << noRun << "Not run yet";
        QTest::newRow("cancelled") << "cancelled"
                                   << "The run was cancelled before this output was ready."
                                   << "1/3 steps · cancelled";
        QTest::newRow("failed") << "failed"
                                << "The run failed before this output was ready."
                                << "1/3 steps · failed";
        QTest::newRow("complete") << "complete"
                                  << "The run produced no value for this output."
                                  << "1/3 steps · complete";
        QTest::newRow("running, but no longer here") << "running" << noRun << "1/3 steps · running";
        // The report is public and can gain phases.
        QTest::newRow("unknown") << "paused" << noRun << "1/3 steps · paused";
    }

    void aRunWithoutTheOutput()
    {
        QFETCH(QString, phase);
        QFETCH(QString, text);
        QFETCH(QString, progress);
        WorkspaceStartup startup;
        startup.workflowData = sourceGraph("use", 7);
        WorkspaceState state{startup};
        QWidget window;
        WorkspaceUsePanel panel{state, window};
        panel.build(new QHBoxLayout(&window));
        panel.refreshProgress({{"phase", phase}, {"completed", 1}, {"total", 3}});
        const QLabel* result{window.findChild<QLabel*>("useResult")};
        QCOMPARE(result->text(), text);
        QCOMPARE(result->property("problem").toBool(), text != "Run the pipeline to view its output");
        QCOMPARE(window.findChild<QLabel*>("useProgress")->text(), progress);
    }

    void modeSwitchCommitsFocusedDraft_data()
    {
        QTest::addColumn<bool>("initialUseMode");
        QTest::addColumn<bool>("deleteOnCommit");
        QTest::newRow("build-to-use") << false << false;
        QTest::newRow("use-to-build") << true << false;
        QTest::newRow("build-to-use-host-deletes") << false << true;
        QTest::newRow("use-to-build-host-deletes") << true << true;
    }

    void modeSwitchCommitsFocusedDraft()
    {
        QFETCH(bool, initialUseMode);
        QFETCH(bool, deleteOnCommit);
        WorkflowWorkspaceWidgetOptions options{opts()};
        options.initialWorkflowData = readFile(example("component.project.json"));
        auto workspaceWidget{std::make_unique<WorkflowWorkspaceWidget>(std::move(options))};
        workspaceWidget->setUseMode(initialUseMode);
        show(*workspaceWidget);

        QLineEdit* field{initialUseMode ? useField(*workspaceWidget, "first-factor")
                                        : workspaceWidget->findChild<QLineEdit*>("param-first-factor")};
        QVERIFY(field && field->isVisible());
        workspaceWidget->activateWindow();
        QTRY_COMPARE(QApplication::activeWindow(), workspaceWidget.get());
        field->setFocus();
        field->selectAll();
        QTest::keyClicks(field, "4");
        QVERIFY(field->hasFocus() && field->isModified());
        const Object graph{workspaceWidget->activeGraph()};
        const auto factor{[](const Object& graph)
                          { return findNode(graph, "tool")["params"].toObject()["first-factor"].toInt(3); }};
        QCOMPARE(factor(graph), 3);

        int notifications{0};
        const QMetaObject::Connection connection{connect(
            workspaceWidget.get(), &WorkflowWorkspaceWidget::workspaceChanged, this,
            [&](const Object& workspace)
            {
                ++notifications;
                QCOMPARE(factor(workspace["graph"].toObject()), 4);
                QCOMPARE(workspaceWidget->useMode(), !initialUseMode);
                if (deleteOnCommit)
                    workspaceWidget.reset();
            },
            Qt::DirectConnection)};

        workspaceWidget->setUseMode(!initialUseMode);
        QCOMPARE(notifications, 1);
        if (deleteOnCommit)
        {
            QVERIFY(!workspaceWidget);
            return;
        }

        disconnect(connection);
        QCOMPARE(workspaceWidget->useMode(), !initialUseMode);
        QCOMPARE(factor(workspaceWidget->activeGraph()), 4);
        workspaceWidget->undo();
        QCOMPARE(workspaceWidget->activeGraph(), graph);
        QCOMPARE(workspaceWidget->useMode(), !initialUseMode);
    }
};

static const TestArea<UseModeTests> area{"useMode"};
#include "useMode.moc"
