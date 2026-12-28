#include "support.h"
#include "imageDemo.h"
#include "imagePreviewWidget.h"
#include "imageViewerWidget.h"
#include "../../src/workspace/ui/workspaceGanttPanel.h"
#include <smartflow/component.h>
#include <smartflow/componentStorage.h>
#include <smartflow/graphData.h>
#include <smartflow/project.h>
#include <smartflow/workspaceData.h>
#include <QtWidgets>
#include <memory>

using namespace smartflow;

/// @brief Creating, inserting, expanding, updating and exchanging components.
class ComponentTests final : public WorkspaceTest
{
    Q_OBJECT

  private slots:

    void refusedComponentTransformLeavesWorkspaceWidgetIntact_data()
    {
        QTest::addColumn<bool>("collapsing");
        QTest::newRow("unmapped-expansion") << false;
        QTest::newRow("cyclic-collapse") << true;
    }

    void refusedComponentTransformLeavesWorkspaceWidgetIntact()
    {
        QFETCH(bool, collapsing);
        const QString file{profile()};
        WorkflowWorkspaceWidgetOptions options{opts(file)};
        if (collapsing)
        {
            options.initialWorkflowData =
                graphOf("chain",
                        {node("source", "number.source", "constant"), node("a", "number.scale", "multiply-native"),
                         node("b", "number.scale", "multiply-native")},
                        {wire("source", "number", "a"), wire("a", "number", "b")});
        }
        else
        {
            options.initialWorkflowData = readFile(example("component.project.json"));
            auto graphs = options.initialWorkflowData["graphs"].toArray();
            auto graph{graphs.first().toObject()};
            auto edges = graph["edges"].toArray();
            auto edge{edges.first().toObject()};
            auto target{edge["to"].toObject()};
            target["port"] = "ghost";
            edge["to"] = target;
            edges[0] = edge;
            graph["edges"] = edges;
            graphs[0] = graph;
            options.initialWorkflowData["graphs"] = graphs;
        }
        WorkflowWorkspaceWidget workspaceWidget{options};
        show(workspaceWidget);
        QTest::keyClick(canvas(workspaceWidget), Qt::Key_Left);
        const Object before{workspaceWidget.project()};
        const Object saved{readFile(file)};
        QSignalSpy changes{&workspaceWidget, &WorkflowWorkspaceWidget::projectChanged};
        QSignalSpy diagnostics{&workspaceWidget, &WorkflowWorkspaceWidget::diagnostic};
        if (collapsing)
        {
            const QStringList chosen{"source", "b"};
            const Object choice{componentCandidates(workspaceWidget.activeGraph(), options.registry, chosen)};
            QVERIFY(workspaceWidget.createComponent(chosen, "Wrap around a", choice).isEmpty());
            QVERIFY(banner(workspaceWidget).contains("would form a cycle"));
        }
        else
        {
            QVERIFY(!workspaceWidget.expandInstance("tool"));
            QVERIFY(banner(workspaceWidget).contains("ghost"));
        }
        QCOMPARE(diagnostics.size(), 1);
        QCOMPARE(changes.size(), 0);
        QCOMPARE(workspaceWidget.project(), before);
        QCOMPARE(readFile(file), saved);
        QVERIFY(!button(workspaceWidget, "Undo")->isEnabled());
    }

    void mixedComponentViewerUsesDeclaredPrimaryOutput()
    {
        WorkflowWorkspaceWidgetOptions options{opts()};
        demo::addImageSteps(options.registry);
        const Object graph{readFile(example("image-contours.graph.json"))};
        const QStringList chosen{nodeIds(graph)};
        const auto pack{[&](bool scalarPrimary)
                        {
                            const Object count{{"id", "zCount"}, {"node", "contours"}, {"port", "objects"}};
                            const Object image{{"id", "aImage"}, {"node", "contours"}, {"port", "image"}};
                            const Object choice{{"outputs", scalarPrimary ? Array{count, image} : Array{image, count}}};
                            const Object definition{
                                makeComponent(graph, options.registry, chosen, "mixed", "Mixed result", choice)};
                            return collapsed(graph, chosen, definition, "tool");
                        }};
        options.initialWorkflowData = pack(true);
        auto viewer{new demo::ImageViewerWidget};
        options.viewer = viewer;
        WorkflowWorkspaceWidget workspaceWidget{options};
        viewer->attach(workspaceWidget);
        show(workspaceWidget);
        auto* value{viewer->findChild<QLabel*>("resultValue")};
        auto* viewedPort{viewer->findChild<QLabel*>("viewedPort")};
        auto* preview{dynamic_cast<demo::ImagePreviewWidget*>(viewer->findChild<QLabel*>("imagePreview"))};
        QVERIFY(value && viewedPort && preview);
        QVERIFY(viewedPort->text().contains("zCount"));
        QSignalSpy finished{&workspaceWidget, &WorkflowWorkspaceWidget::finished};
        workspaceWidget.start();
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 10000);
        QCOMPARE(value->text(), "3");
        QCOMPARE(workspaceWidget.lastRun()["outputs"].toObject().value("tool"), QJsonValue{3});
        chooseViewerPort(workspaceWidget, {45, 35}, "Outputs", "aImage");
        QTRY_VERIFY(!preview->imageSize().isEmpty());
        workspaceWidget.setUseMode(true);
        QVERIFY(viewedPort->text().contains("aImage"));
        QVERIFY(preview->isVisible());
        workspaceWidget.setUseMode(false);
        chooseViewerPort(workspaceWidget, {45, 35}, "Outputs", "zCount");
        QCOMPARE(value->text(), "3");
        QVERIFY(preview->imageSize().isEmpty());
        QVERIFY(workspaceWidget.loadDocument(pack(false)));
        QVERIFY(viewedPort->text().contains("aImage"));
        QVERIFY(preview->imageSize().isEmpty());
        workspaceWidget.start();
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 2, 10000);
        QTRY_VERIFY(!preview->imageSize().isEmpty());
        QVERIFY(workspaceWidget.lastRun()["outputs"].toObject().value("tool").isObject());
    }

    void componentDialogClosesDuringCellEdit()
    {
        // The dialog hides when the editor goes, and that ends the edit of a cell in it.
        auto editor{std::make_unique<WorkflowWorkspaceWidget>(opts())};
        show(*editor);
        componentAction(*editor, "Create component…")->trigger();
        QPointer<QDialog> dialog{componentDialog(*editor)};
        QVERIFY(dialog && QTest::qWaitForWindowActive(dialog));
        QTableWidget* outputs{dialog->findChild<QTableWidget*>("componentOutputs")};
        dialog->findChild<QTabWidget*>("componentTabs")->setCurrentWidget(outputs);
        outputs->editItem(outputs->item(0, 3));
        QLineEdit* cell{outputs->viewport()->findChild<QLineEdit*>()};
        QVERIFY(cell);
        QTRY_VERIFY(cell->hasFocus());
        QTest::keyClicks(cell, "renamed");
        int ended{0};
        connect(outputs, &QTableWidget::itemChanged, this, [&] { ++ended; });
        // Qt's accessibility cache keeps a stale entry for a widget that goes without this signal, and the
        // next dialog at the same address crashes on it.
        QSignalSpy destroyed{dialog, &QObject::destroyed};
        editor.reset();
        QVERIFY(!dialog);
        QCOMPARE(ended, 1);
        QCOMPARE(destroyed.size(), 1);
    }

    void componentDialogKeepsItsOwnRefusal()
    {
        WorkflowWorkspaceWidget workspaceWidget{opts()};
        show(workspaceWidget);
        componentAction(workspaceWidget, "Create component…")->trigger();
        QDialog* dialog{componentDialog(workspaceWidget)};
        QVERIFY(dialog);
        bool nested{false};
        connect(
            &workspaceWidget, &WorkflowWorkspaceWidget::diagnostic, this,
            [&]
            {
                if (nested)
                    return;
                nested = true;
                workspaceWidget.createComponent({}, "Another request", {});
            },
            Qt::DirectConnection);
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        QVERIFY(nested);
        QLabel* issue{dialog->findChild<QLabel*>("componentIssue")};
        QVERIFY(issue && issue->isVisible());
        QCOMPARE(issue->text(), "Enter a title for the component.");
        QVERIFY(workspaceWidget.project()["components"].toArray().isEmpty());
    }

    void componentFromDialog()
    {
        QString file{profile()};
        WorkflowWorkspaceWidgetOptions o{opts(file)};
        o.initialWorkflowData = Object{{"workspaceVersion", 1}, {"graph", chain()}, {"selection", "a"}};
        WorkflowWorkspaceWidget e{o};
        show(e);
        const Object original{e.workspace()};
        QMenu* launcher{e.findChild<QMenu*>("componentsMenu")};
        QVERIFY(launcher && launcher->menuAction()->isVisible());
        QCOMPARE(launcher->accessibleName(), "Components");
        QSignalSpy projects{&e, &WorkflowWorkspaceWidget::projectChanged};
        QSignalSpy workspaceChanges{&e, &WorkflowWorkspaceWidget::workspaceChanged};
        QSignalSpy diagnostics{&e, &WorkflowWorkspaceWidget::diagnostic};
        QAction* create{componentAction(e, "Create component…")};
        QVERIFY(create);
        create->trigger();
        QDialog* dialog{componentDialog(e)};
        QVERIFY(dialog && dialog->isVisible());
        QLineEdit* title{dialog->findChild<QLineEdit*>("componentTitle")};
        QListWidget* steps{dialog->findChild<QListWidget*>("componentNodes")};
        QTableWidget* inputs{dialog->findChild<QTableWidget*>("componentInputs")};
        QTableWidget* outputs{dialog->findChild<QTableWidget*>("componentOutputs")};
        QTableWidget* controls{dialog->findChild<QTableWidget*>("componentControls")};
        QLabel* issue{dialog->findChild<QLabel*>("componentIssue")};
        QLabel* note{dialog->findChild<QLabel*>("componentNote")};
        QTabWidget* tabs{dialog->findChild<QTabWidget*>("componentTabs")};
        QPushButton* ok{dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)};
        QVERIFY(title && steps && inputs && outputs && controls && issue && note && tabs && ok);
        QCOMPARE(dialog->focusWidget(), title);
        QCOMPARE(title->accessibleName(), "Title");
        QVERIFY(!steps->accessibleName().isEmpty() && !inputs->accessibleName().isEmpty());
        QVERIFY(note->text().contains("stays in the project library"));
        QCOMPARE(tabs->count(), 3);
        QCOMPARE(tabs->tabText(0).remove('&') + tabs->tabText(1).remove('&') + tabs->tabText(2).remove('&'),
                 "InputsOutputsControls");
        QCOMPARE(inputs->horizontalHeaderItem(0)->text(), "Expose");
        QCOMPARE(inputs->horizontalHeaderItem(2)->text(), "Port");
        QCOMPARE(controls->horizontalHeaderItem(2)->text(), "Parameter");
        QCOMPARE(controls->horizontalHeaderItem(3)->text(), "Name");
        QVERIFY(!issue->isVisible());
        // The selected step is checked. Both its wires leave the choice, so those rows are exposed
        // and locked. Its parameter is offered and not exposed.
        QCOMPARE(steps->count(), 4);
        QCOMPARE(checkedSteps(steps), QStringList{"a"});
        QCOMPARE(inputs->rowCount(), 1);
        QCOMPARE(cells(inputs, 0), QStringList({"a", "number", "number"}));
        QCOMPARE(inputs->item(0, 0)->checkState(), Qt::Checked);
        QVERIFY(!(inputs->item(0, 0)->flags() & Qt::ItemIsEnabled));
        QVERIFY(inputs->item(0, 3)->flags() & Qt::ItemIsEditable);
        QVERIFY(!(inputs->item(0, 1)->flags() & Qt::ItemIsEditable));
        QCOMPARE(outputs->rowCount(), 1);
        QCOMPARE(outputs->item(0, 0)->checkState(), Qt::Checked);
        QVERIFY(!(outputs->item(0, 0)->flags() & Qt::ItemIsEnabled));
        QCOMPARE(controls->rowCount(), 1);
        QCOMPARE(cells(controls, 0), QStringList({"a", "factor", "factor"}));
        QCOMPARE(controls->item(0, 0)->checkState(), Qt::Unchecked);
        QVERIFY(controls->item(0, 0)->flags() & Qt::ItemIsUserCheckable);
        // With the next step checked too the wire between them is inside: one input, and of the two
        // outputs only the one that leaves is exposed.
        steps->item(2)->setCheckState(Qt::Checked);
        QCOMPARE(checkedSteps(steps), QStringList({"a", "b"}));
        QCOMPARE(inputs->rowCount(), 1);
        QCOMPARE(cells(inputs, 0), QStringList({"a", "number", "number"}));
        QCOMPARE(outputs->rowCount(), 2);
        QCOMPARE(cells(outputs, 0), QStringList({"a", "number", "a.number"}));
        QCOMPARE(outputs->item(0, 0)->checkState(), Qt::Unchecked);
        QVERIFY(outputs->item(0, 0)->flags() & Qt::ItemIsUserCheckable);
        QCOMPARE(cells(outputs, 1), QStringList({"b", "number", "b.number"}));
        QCOMPARE(outputs->item(1, 0)->checkState(), Qt::Checked);
        QVERIFY(!(outputs->item(1, 0)->flags() & Qt::ItemIsEnabled));
        QCOMPARE(controls->rowCount(), 2);
        // Without a title nothing is created. The reason is shown in the dialog, which stays open.
        ok->click();
        QVERIFY(dialog->isVisible() && issue->isVisible());
        QVERIFY(issue->text().contains("title"));
        QVERIFY(banner(e).contains("title"));
        QCOMPARE(diagnostics.size(), 1);
        QCOMPARE(e.workspace(), original);
        // The same for a name the portable layer refuses.
        title->setText("Scale twice");
        outputs->item(1, 3)->setText("not an id");
        ok->click();
        QVERIFY(dialog->isVisible() && issue->isVisible());
        QVERIFY2(issue->text().contains("output name \"not an id\" is not valid"), qPrintable(issue->text()));
        QCOMPARE(diagnostics.size(), 2);
        QCOMPARE(e.workspace(), original);
        QVERIFY(e.project()["components"].toArray().isEmpty());
        QCOMPARE(projects.size(), 0);
        QCOMPARE(workspaceChanges.size(), 0);
        QVERIFY(!QFile::exists(file));
        QVERIFY(!button(e, "Undo")->isEnabled());
        // What was chosen for a row stays with it while the steps change.
        outputs->item(1, 3)->setText("result");
        controls->item(0, 0)->setCheckState(Qt::Checked);
        controls->item(0, 3)->setText("first-factor");
        steps->item(2)->setCheckState(Qt::Unchecked);
        QCOMPARE(outputs->rowCount(), 1);
        steps->item(2)->setCheckState(Qt::Checked);
        QCOMPARE(cells(outputs, 1), QStringList({"b", "number", "result"}));
        QCOMPARE(cells(controls, 0), QStringList({"a", "factor", "first-factor"}));
        QCOMPARE(controls->item(0, 0)->checkState(), Qt::Checked);
        QCOMPARE(controls->item(1, 0)->checkState(), Qt::Unchecked);
        ok->click();
        QTest::qWait(1);
        QVERIFY(!componentDialog(e));
        // One instance stands where the first step stood, wired as the steps were, and is selected.
        const Object packed{e.workspace()};
        const Object g{e.activeGraph()};
        QCOMPARE(nodeIds(g), QStringList({"source", "scale-twice", "sink"}));
        const Object instance{findNode(g, "scale-twice")};
        const auto component{instance["component"].toObject()};
        QVERIFY(isInstance(instance));
        QCOMPARE(component["id"].toString(), "scale-twice");
        QCOMPARE(component["title"].toString(), "Scale twice");
        QCOMPARE(instance["algorithm"].toObject(), ref("scale-twice"));
        QCOMPARE(packed["selection"].toString(), "scale-twice");
        auto positions{packed["positions"].toObject()};
        QCOMPARE(positions["scale-twice"], original["positions"].toObject()["a"]);
        QCOMPARE(positions.keys(), QStringList({"scale-twice", "sink", "source"}));
        QCOMPARE(g["edges"].toArray(),
                 Array({Object{{"from", endpoint("source", "number")}, {"to", endpoint("scale-twice", "number")}},
                        Object{{"from", endpoint("scale-twice", "result")}, {"to", endpoint("sink", "number")}}}));
        const std::optional<Step> packedStep{stepOf(o.registry, instance)};
        QVERIFY(packedStep);
        QCOMPARE(portNames(packedStep->inputs), QStringList{"number"});
        QCOMPARE(packedStep->inputs.first().type, "number@1");
        QCOMPARE(portNames(packedStep->outputs), QStringList{"result"});
        QCOMPARE(packedStep->outputs.first().type, "number@1");
        const std::optional<Method> exposed{methodOf(o.registry, instance)};
        QVERIFY(exposed);
        QCOMPARE(defaults(*exposed).keys(), QStringList{"first-factor"});
        QVERIFY(banner(e).isEmpty());
        // The library holds the component, and both reach the signals and the recovery file.
        QCOMPARE(e.project()["components"].toArray(), Array{component});
        QCOMPARE(workspaceChanges.size(), 1);
        QCOMPARE(projects.size(), 1);
        QCOMPARE(projects.last()[0].toJsonObject(), e.project());
        Object disk{readFile(file)};
        QCOMPARE(disk["components"].toArray(), Array{component});
        QCOMPARE(workspaceOf(readProject(disk, false)), packed);
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QCOMPARE(output(e, "sink").toInt(), 42);
        QCOMPARE(e.lastRun()["values"].toObject()["scale-twice"].toObject(), Object({{"result", 42}}));
        // One undo brings the steps back where they were. The library keeps the component.
        e.undo();
        QCOMPARE(e.activeGraph(), original["graph"].toObject());
        QCOMPARE(e.workspace()["positions"], original["positions"]);
        QCOMPARE(e.project()["components"].toArray(), Array{component});
        e.redo();
        QCOMPARE(e.activeGraph(), g);
        QCOMPARE(e.workspace()["positions"], packed["positions"]);
        // An instance is listed but cannot go into another component, not even when it is the selected
        // step. The same title gets a new ID.
        QTest::mouseClick(canvas(e), Qt::LeftButton, {}, QPoint(228, 35));
        QCOMPARE(e.workspace()["selection"].toString(), "scale-twice");
        create->trigger();
        dialog = componentDialog(e);
        QVERIFY(dialog);
        steps = dialog->findChild<QListWidget*>("componentNodes");
        QCOMPARE(steps->count(), 3);
        QVERIFY(!(steps->item(1)->flags() & Qt::ItemIsEnabled));
        QVERIFY(steps->item(1)->text().contains("nesting is not supported"));
        QVERIFY(checkedSteps(steps).isEmpty());
        dialog->findChild<QLineEdit*>("componentTitle")->setText(" Scale  TWICE! ");
        steps->item(2)->setCheckState(Qt::Checked);
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        QTest::qWait(1);
        QVERIFY(!componentDialog(e));
        QCOMPARE(nodeIds(e.activeGraph()), QStringList({"source", "scale-twice", "scale-twice-2"}));
        QCOMPARE(library(e), QStringList({"scale-twice@1", "scale-twice-2@1"}));
        QCOMPARE(findNode(e.activeGraph(), "scale-twice-2")["component"].toObject()["title"].toString(),
                 "Scale  TWICE!");
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 2, 5000);
        QCOMPARE(output(e, "scale-twice-2").toInt(), 42);
        // Cancel after a refusal changes nothing and takes the refusal off the banner.
        Object kept{e.project()};
        create->trigger();
        dialog = componentDialog(e);
        QVERIFY(dialog);
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        QVERIFY(banner(e).contains("title"));
        dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();
        QTest::qWait(1);
        QVERIFY(!componentDialog(e));
        QCOMPARE(e.project(), kept);
        QVERIFY(banner(e).isEmpty());
        // The API refuses in the same way and leaves the workspace intact.
        int messages{static_cast<int>(diagnostics.size())};
        QCOMPARE(e.createComponent({"scale-twice"}, "Nested", {}), QString());
        QVERIFY(banner(e).contains("cannot contain another component"));
        QCOMPARE(e.createComponent({}, "Empty", {}), QString());
        QCOMPARE(diagnostics.size(), messages + 2);
        QCOMPARE(e.project(), kept);
        // A reopened workspace widget has the library and both instances.
        WorkflowWorkspaceWidget reopened{opts(file)};
        show(reopened);
        QCOMPARE(reopened.project(), kept);
        QCOMPARE(library(reopened), QStringList({"scale-twice@1", "scale-twice-2@1"}));
        // An workspace widget that goes while its dialog shows a refusal takes the dialog with it, quietly.
        auto last{new WorkflowWorkspaceWidget(opts())};
        show(*last);
        QSignalSpy late{last, &WorkflowWorkspaceWidget::diagnostic};
        componentAction(*last, "Create component…")->trigger();
        QPointer<QDialog> open{componentDialog(*last)};
        QVERIFY(open && open->isVisible());
        open->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        QCOMPARE(late.size(), 1);
        QObject receiver;
        int after{0};
        connect(last, &WorkflowWorkspaceWidget::diagnostic, &receiver, [&] { ++after; });
        delete last;
        QCoreApplication::processEvents();
        QVERIFY(!open);
        QCOMPARE(after, 0);
    }

    void instanceOnCanvasAndInspector()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        o.initialWorkflowData = readFile(example("component.project.json"));
        WorkflowWorkspaceWidget e{o};
        show(e);
        QWidget* c{canvas(e)};
        const Object initial{e.workspace()};
        const Object graph{e.activeGraph()};
        const Object definition{findNode(graph, "tool")["component"].toObject()};
        QVERIFY(isInstance(findNode(graph, "tool")));
        QCOMPARE(initial["selection"].toString(), "tool");
        QVERIFY(banner(e).isEmpty());
        // The inspector names the component, has no method to choose, and lists the exposed
        // controls with the values the instance uses.
        QLabel* heading{e.findChild<QLabel*>("inspectorTitle")};
        QVERIFY(heading && heading->isVisible());
        QCOMPARE(heading->text(), QString::fromUtf8("Scale twice – Component"));
        QVERIFY(!combo(e, "Method"));
        QWidget* body{e.findChild<QScrollArea*>()->widget()};
        QLineEdit* first{body->findChild<QLineEdit*>("param-first-factor")};
        QLineEdit* second{body->findChild<QLineEdit*>("param-second-factor")};
        QVERIFY(first && second);
        QCOMPARE(first->text(), "3");
        QCOMPARE(second->text(), "2");
        QCOMPARE(first->accessibleName(), "Factor (first-factor)");
        QCOMPARE(second->accessibleName(), "Factor (second-factor)");
        QComboBox* input{combo(e, "number input")};
        QVERIFY(input);
        QCOMPARE(items(input), QStringList({"Disconnected", "source.number"}));
        QCOMPARE(input->currentText(), "source.number");
        // The card has the component's ports: its input is unwired and wired again with the pointer.
        input->setCurrentIndex(0);
        emit input->activated(0);
        QVERIFY(e.activeGraph()["edges"].toArray().isEmpty());
        QVERIFY(banner(e).contains("tool: connect input number."));
        drag(c, {161, 71}, {191, 71});
        QCOMPARE(e.activeGraph(), graph);
        QVERIFY(banner(e).isEmpty());
        e.undo();
        QVERIFY(e.activeGraph()["edges"].toArray().isEmpty());
        e.redo();
        QCOMPARE(e.activeGraph(), graph);
        // It moves like any card, and the move is undone.
        auto at{[&](QPoint world)
                {
                    auto view{e.workspace()["viewport"].toObject()};
                    return QPoint(qRound(world.x() * view["scale"].toDouble() + view["x"].toDouble()),
                                  qRound(world.y() * view["scale"].toDouble() + view["y"].toDouble()));
                }};
        const QPoint sourceCard{60, 30};
        const QPoint toolCard{290, 30};
        drag(c, at(toolCard), at(toolCard + QPoint(0, 80)));
        QCOMPARE(e.activeGraph(), graph);
        QVERIFY(e.workspace()["positions"] != initial["positions"]);
        e.undo();
        QCOMPARE(e.workspace()["positions"], initial["positions"]);
        // A run reports the instance's value by port and colours its card like a step's.
        setDarkCanvasPalette(c);
        const QPoint line{qRound(8 + .75 * (243 + 94)), 85};
        auto settled{[](QColor k) { return k.green() > 180 && k.green() - k.red() > 50 && k.blue() < 200; }};
        QVERIFY(!painted(c, line, settled));
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 10000);
        QCOMPARE(e.lastRun()["phase"].toString(), "complete");
        QCOMPARE(output(e, "tool").toInt(), 42);
        QCOMPARE(e.lastRun()["values"].toObject()["tool"].toObject(), Object({{"number", 42}}));
        QCOMPARE(report(e.lastRun(), "tool").value("status").toString(), "complete");
        QVERIFY(painted(c, line, settled));
        QVERIFY(shows(e, QString::fromUtf8("complete · 42")));
        QCOMPARE(e.findChild<QLabel*>("status")->text(), "Pipeline complete.");
        // The Gantt has a row for each step of the instance and none for the instance itself.
        QTreeWidget* tree{e.findChild<QTreeWidget*>("ganttRows")};
        QCOMPARE(tree->topLevelItemCount(), 3);
        QCOMPARE(tree->topLevelItem(0)->text(0), "source");
        QCOMPARE(tree->topLevelItem(1)->text(0), "tool / first");
        QCOMPARE(tree->topLevelItem(2)->text(0), "tool / second");
        QCOMPARE(tree->topLevelItem(2)->text(1), "complete");
        QCOMPARE(tree->topLevelItem(0)->data(0, Qt::UserRole).toString(), "source");
        QCOMPARE(tree->topLevelItem(1)->data(0, Qt::UserRole).toString(), "tool");
        QVERIFY(tree->topLevelItem(1)->isSelected() && tree->topLevelItem(2)->isSelected());
        QVERIFY(!tree->topLevelItem(0)->isSelected());
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, tree->visualItemRect(tree->topLevelItem(0)).center());
        QCOMPARE(e.workspace()["selection"].toString(), "source");
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, tree->visualItemRect(tree->topLevelItem(2)).center());
        QCOMPARE(e.workspace()["selection"].toString(), "tool");
        QVERIFY(!e.lastRun().isEmpty()); // selecting keeps the run
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, tree->visualItemRect(tree->topLevelItem(1)).center());
        QVERIFY(tree->topLevelItem(1)->isSelected() && tree->topLevelItem(2)->isSelected());
        // A control is edited like a parameter. Its value is saved with the instance, not in the
        // definition, and the next run uses it.
        setParam(e, "first-factor", "nope");
        QVERIFY(shows(e, "Enter a number."));
        QCOMPARE(e.activeGraph(), graph);
        setParam(e, "first-factor", "5");
        Object tuned{findNode(e.activeGraph(), "tool")};
        QCOMPARE(tuned["params"].toObject(), Object({{"first-factor", 5}, {"second-factor", 2}}));
        QCOMPARE(tuned["component"].toObject(), definition);
        QVERIFY(e.lastRun().isEmpty());
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 2, 10000);
        QCOMPARE(output(e, "tool").toInt(), 70);
        e.undo();
        QCOMPARE(e.activeGraph(), graph);
        // A second instance takes the first one's output: its port is offered by name and wired.
        QCOMPARE(e.insertComponent(definition), QStringList{"scale-twice"});
        QCOMPARE(e.workspace()["selection"].toString(), "scale-twice");
        input = combo(e, "number input");
        QVERIFY(input);
        QCOMPARE(items(input), QStringList({"Disconnected", "source.number", "tool.number"}));
        QCOMPARE(input->currentText(), "Disconnected");
        int from{input->findText("tool.number")};
        input->setCurrentIndex(from);
        emit input->activated(from);
        QVERIFY(e.activeGraph()["edges"].toArray().contains(
            Object{{"from", endpoint("tool", "number")}, {"to", endpoint("scale-twice", "number")}}));
        QVERIFY(banner(e).isEmpty());
        // A wire back would loop through the instance.
        input = nullptr;
        QTest::mouseClick(c, Qt::LeftButton, {}, at(toolCard));
        QCOMPARE(e.workspace()["selection"].toString(), "tool");
        input = combo(e, "number input");
        QCOMPARE(items(input), QStringList({"Disconnected", "source.number"}));
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 3, 15000);
        QCOMPARE(output(e, "scale-twice").toInt(), 252);
        QCOMPARE(e.lastRun()["total"].toInt(), 5);
        QCOMPARE(tree->topLevelItemCount(), 5);
        QCOMPARE(tree->topLevelItem(4)->text(0), "scale-twice / second");
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, tree->visualItemRect(tree->topLevelItem(4)).center());
        QCOMPARE(e.workspace()["selection"].toString(), "scale-twice");
        // Delete removes an instance with its wires, and undo brings both back.
        Object both{e.activeGraph()};
        c->setFocus();
        QTest::keyClick(c, Qt::Key_Delete);
        QCOMPARE(nodeIds(e.activeGraph()), QStringList({"source", "tool"}));
        QCOMPARE(e.activeGraph()["edges"].toArray().size(), 1);
        e.undo();
        QCOMPARE(e.activeGraph(), both);
    }

    void insertExpandUpdateComponents()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        o.initialWorkflowData = readFile(example("component.project.json"));
        WorkflowWorkspaceWidget e{o};
        show(e);
        const Object initial{e.workspace()};
        const Object graph{e.activeGraph()};
        const Object v1{readFile(example("scale-twice.component.json"))};
        QCOMPARE(e.project()["components"].toArray(), Array{v1});
        QSignalSpy diagnostics{&e, &WorkflowWorkspaceWidget::diagnostic};
        QAction* expand{componentAction(e, "Expand selected component")};
        QAction* update{componentAction(e, "Update selected from library")};
        QAction* copy{componentAction(e, "Edit a copy of selected…")};
        QVERIFY(expand && update && copy);
        QVERIFY(expand->isEnabled() && copy->isEnabled());
        QVERIFY(!update->isEnabled()); // the instance holds what the library holds
        // Undoing an insertion selects the first step, so the instance is picked again on the canvas.
        auto pickTool{[&]
                      {
                          QTest::mouseClick(canvas(e), Qt::LeftButton, {}, QPoint(228, 35));
                          QCOMPARE(e.workspace()["selection"].toString(), "tool");
                      }};
        // Insert lists the library, with one node as the default of two ways.
        const QString name{"Scale twice (scale-twice v1)"};
        QAction* listed{libraryAction(e, "componentInsert", name)};
        QVERIFY(listed && listed->menu());
        QAction* whole{entry(listed->menu(), "As one node")};
        QAction* steps{entry(listed->menu(), "As separate steps")};
        QVERIFY(whole && steps);
        QCOMPARE(listed->menu()->defaultAction(), whole);
        whole->trigger();
        QCOMPARE(nodeIds(e.activeGraph()), QStringList({"source", "tool", "scale-twice"}));
        Object added{findNode(e.activeGraph(), "scale-twice")};
        QCOMPARE(added["component"].toObject(), v1);
        QCOMPARE(e.activeGraph()["edges"], graph["edges"]);
        QCOMPARE(e.workspace()["selection"].toString(), "scale-twice");
        QVERIFY(banner(e).contains("scale-twice: connect input number."));
        // The new card is below the selected one, clear of the others.
        auto positions{e.workspace()["positions"].toObject()};
        QCOMPARE(positions["scale-twice"].toObject(), Object({{"x", 243}, {"y", 176}}));
        e.undo();
        QCOMPARE(e.workspace()["positions"], initial["positions"]);
        QCOMPARE(e.activeGraph(), graph);
        pickTool();
        // As separate steps the body is copied with its inner wire, as one edit.
        listed = libraryAction(e, "componentInsert", name);
        QVERIFY(listed && listed->menu());
        entry(listed->menu(), "As separate steps")->trigger();
        QCOMPARE(nodeIds(e.activeGraph()), QStringList({"source", "tool", "first", "second"}));
        QVERIFY(!isInstance(findNode(e.activeGraph(), "first")));
        QCOMPARE(findNode(e.activeGraph(), "second")["params"].toObject(), Object({{"factor", 2}}));
        QCOMPARE(e.activeGraph()["edges"].toArray().size(), 2);
        QVERIFY(e.activeGraph()["edges"].toArray().contains(wire("first", "number", "second")));
        QCOMPARE(e.workspace()["selection"].toString(), "first");
        positions = e.workspace()["positions"].toObject();
        QCOMPARE(positions["first"].toObject(), Object({{"x", 243}, {"y", 176}}));
        QCOMPARE(positions["second"].toObject(), Object({{"x", 469}, {"y", 176}}));
        QVERIFY(!expand->isEnabled() && !copy->isEnabled()); // a plain step is selected
        e.undo();
        QCOMPARE(e.activeGraph(), graph);
        pickTool();
        QVERIFY(expand->isEnabled());
        // The API returns the new nodes, and refuses what is not a component.
        QCOMPARE(e.insertComponent(v1, false), QStringList({"first", "second"}));
        QCOMPARE(e.insertComponent(v1, false), QStringList({"first-2", "second-2"}));
        e.undo();
        e.undo();
        pickTool();
        int messages{static_cast<int>(diagnostics.size())};
        QCOMPARE(e.insertComponent(Object{{"id", "later"}}), QStringList());
        QCOMPARE(diagnostics.size(), messages + 1);
        QVERIFY(banner(e).contains("version-1 component"));
        QCOMPARE(e.workspace(), initial);
        // Expand puts the steps in the instance's place with its control values and its wires.
        expand->trigger();
        QCOMPARE(nodeIds(e.activeGraph()), QStringList({"source", "first", "second"}));
        QCOMPARE(e.activeGraph()["edges"].toArray(),
                 Array({wire("first", "number", "second"), wire("source", "number", "first")}));
        QCOMPARE(findNode(e.activeGraph(), "first")["params"].toObject(), Object({{"factor", 3}}));
        QCOMPARE(findNode(e.activeGraph(), "second")["params"].toObject(), Object({{"factor", 2}}));
        positions = e.workspace()["positions"].toObject();
        QCOMPARE(positions["first"], initial["positions"].toObject()["tool"]);
        QCOMPARE(positions["second"].toObject(), Object({{"x", 469}, {"y", 20}}));
        QCOMPARE(positions.keys(), QStringList({"first", "second", "source"}));
        QCOMPARE(e.workspace()["selection"].toString(), "first");
        QVERIFY(banner(e).isEmpty());
        QVERIFY(!expand->isEnabled());
        e.undo();
        QCOMPARE(e.activeGraph(), graph);
        QCOMPARE(e.workspace()["positions"], initial["positions"]);
        e.redo();
        QCOMPARE(nodeIds(e.activeGraph()), QStringList({"source", "first", "second"}));
        e.undo();
        QVERIFY(!e.expandInstance("source"));
        QVERIFY(banner(e).contains("not a usable component"));
        QCOMPARE(e.activeGraph(), graph);
        // A newer definition in the library can replace the one the instance holds. A control that is
        // gone loses its value; the wires stay.
        pickTool();
        Object v2{v1};
        v2["version"] = 2;
        v2["title"] = "Scale twice more";
        v2["controls"] = Array{v1["controls"].toArray().first()};
        QVERIFY(e.addComponent(v2));
        QVERIFY(update->isEnabled());
        setParam(e, "first-factor", "5");
        Object tuned{e.activeGraph()};
        update->trigger();
        Object updated{findNode(e.activeGraph(), "tool")};
        QCOMPARE(updated["component"].toObject(), v2);
        QCOMPARE(updated["algorithm"].toObject(), ref("scale-twice", 2));
        QCOMPARE(updated["params"].toObject(), Object({{"first-factor", 5}}));
        QCOMPARE(e.activeGraph()["edges"], graph["edges"]);
        QCOMPARE(e.workspace()["selection"].toString(), "tool");
        QVERIFY(banner(e).isEmpty());
        QVERIFY(!update->isEnabled());
        QCOMPARE(e.findChild<QLabel*>("inspectorTitle")->text(), QString::fromUtf8("Scale twice more – Component"));
        QVERIFY(!e.findChild<QScrollArea*>()->widget()->findChild<QLineEdit*>("param-second-factor"));
        e.undo();
        QCOMPARE(e.activeGraph(), tuned);
        QVERIFY(update->isEnabled());
        e.redo();
        QCOMPARE(findNode(e.activeGraph(), "tool")["component"].toObject(), v2);
        // A definition without the input that is wired here is refused, until the wire is gone.
        Object v3{v2};
        v3["version"] = 3;
        auto renamed{v2["inputs"].toArray().first().toObject()};
        renamed["id"] = "value";
        v3["inputs"] = Array{renamed};
        QVERIFY(e.addComponent(v3));
        QVERIFY(update->isEnabled());
        Object before{e.project()};
        messages = diagnostics.size();
        update->trigger();
        QVERIFY(banner(e).contains("no matching input number"));
        QCOMPARE(diagnostics.size(), messages + 1);
        QCOMPARE(e.project(), before);
        QComboBox* input{combo(e, "number input")};
        QVERIFY(input);
        input->setCurrentIndex(0);
        emit input->activated(0);
        update->trigger();
        QCOMPARE(findNode(e.activeGraph(), "tool")["component"].toObject(), v3);
        QVERIFY(combo(e, "value input"));
        e.undo();
        e.undo();
        QCOMPARE(e.project(), before);
        // Edit a copy opens the body as another graph of the project, with its own history.
        copy->trigger();
        QCOMPARE(graphIds(e.project()), QStringList({"component-demo", "scale-twice"}));
        QCOMPARE(activeGraph(e.project()), "scale-twice");
        QCOMPARE(e.activeGraph()["nodes"], v2["graph"].toObject()["nodes"]);
        QCOMPARE(e.activeGraph()["edges"], v2["graph"].toObject()["edges"]);
        QCOMPARE(checkedGraph(e), "scale-twice");
        QVERIFY(!button(e, "Undo")->isEnabled());
        QVERIFY(!copy->isEnabled());
        QVERIFY(e.setActiveGraph("component-demo"));
        QVERIFY(button(e, "Undo")->isEnabled());
        copy->trigger();
        QCOMPARE(graphIds(e.project()), QStringList({"component-demo", "scale-twice", "scale-twice-2"}));
        QVERIFY(e.setActiveGraph("component-demo"));
        // A used entry reports where it is used before asking for confirmation.
        QCOMPARE(library(e), QStringList({"scale-twice@1", "scale-twice@2", "scale-twice@3"}));
        QAction* gone{libraryAction(e, "componentRemove", "Scale twice more (scale-twice v2)")};
        QVERIFY(gone);
        before = e.project();
        bool confirmed{false};
        QTimer confirmation;
        confirmation.setSingleShot(true);
        connect(&confirmation, &QTimer::timeout, &e,
                [&]
                {
                    if (auto* box{qobject_cast<QMessageBox*>(QApplication::activeModalWidget())})
                    {
                        confirmed = true;
                        box->reject();
                    }
                });
        confirmation.start(0);
        gone->trigger();
        confirmation.stop();
        QVERIFY(!confirmed);
        QVERIFY(banner(e).contains("scale-twice version 2 is used in component-demo"));
        QCOMPARE(e.project(), before);
        QCOMPARE(findNode(e.activeGraph(), "tool")["component"].toObject(), v2);
        QCOMPARE(e.activeGraph(), workspaceOf(before, "component-demo")["graph"].toObject());
        QVERIFY(!e.removeComponent("scale-twice", 2));
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 10000);
        QCOMPARE(output(e, "tool").toInt(), 70);

        QVERIFY(e.expandInstance("tool"));
        gone = libraryAction(e, "componentRemove", "Scale twice more (scale-twice v2)");
        QVERIFY(gone);
        before = e.project();
        answer(QMessageBox::Cancel);
        gone->trigger();
        QCOMPARE(e.project(), before);
        answer(QMessageBox::Yes);
        gone->trigger();
        QCOMPARE(library(e), QStringList({"scale-twice@1", "scale-twice@3"}));
        QVERIFY(!libraryAction(e, "componentRemove", "Scale twice more (scale-twice v2)"));
        QVERIFY(!e.removeComponent("scale-twice", 2));
        QVERIFY(banner(e).contains("no component scale-twice version 2"));
        QVERIFY(e.removeComponent("scale-twice", 3));
        QVERIFY(e.removeComponent("scale-twice", 1));
        QVERIFY(library(e).isEmpty());
        QVERIFY(libraryAction(e, "componentInsert", "No components in this project"));
        QVERIFY(!libraryAction(e, "componentInsert", "No components in this project")->isEnabled());
    }

    void componentUpdateIsMonotonic()
    {
        WorkflowWorkspaceWidgetOptions options{opts()};
        Object project{readProject(readFile(example("component.project.json")))};
        auto graphs = project["graphs"].toArray();
        auto graph{graphs.first().toObject()};
        auto nodes = graph["nodes"].toArray();
        const auto tool{nodes[1].toObject()};
        auto definition{tool["component"].toObject()};
        const qint64 version{9'007'199'254'740'992};
        definition["version"] = version;
        nodes[1] = instanceNode(definition, "tool", tool["params"].toObject());
        graph["nodes"] = nodes;
        graphs[0] = graph;
        project["graphs"] = graphs;
        options.initialWorkflowData = project;
        WorkflowWorkspaceWidget workspaceWidget{options};
        show(workspaceWidget);
        auto* update{componentAction(workspaceWidget, "Update selected from library")};
        QVERIFY(update && !update->isEnabled()); // The library has only v1.
        QCOMPARE(workspaceWidget.workspace()["selection"].toString(), "tool");

        Object alternate{definition};
        alternate["title"] = "Different definition at the same version";
        QVERIFY(!workspaceWidget.addComponent(alternate));
        QVERIFY(!update->isEnabled());
        QCOMPARE(workspaceWidget.activeGraph(), graph);

        Object incompatible{definition};
        incompatible["version"] = version + 1;
        auto inputs = incompatible["inputs"].toArray();
        auto input{inputs.first().toObject()};
        input["id"] = "amount";
        inputs[0] = input;
        incompatible["inputs"] = inputs;
        QVERIFY(workspaceWidget.addComponent(incompatible));
        QVERIFY(update->isEnabled());
        QSignalSpy diagnostics{&workspaceWidget, &WorkflowWorkspaceWidget::diagnostic};
        update->trigger();
        QCOMPARE(diagnostics.size(), 1);
        QVERIFY(diagnostics.first().first().toString().contains("no matching input number"));
        QCOMPARE(workspaceWidget.activeGraph(), graph);

        QVERIFY(!workspaceWidget.removeComponentVersion("scale-twice", version));
        QVERIFY(update->isEnabled()); // The adjacent version is still in the library.
        QVERIFY(workspaceWidget.removeComponentVersion("scale-twice", version + 1));
        QVERIFY(!update->isEnabled());
        QVERIFY(workspaceWidget.expandInstance("tool"));
        QVERIFY(workspaceWidget.removeComponentVersion("scale-twice", version));
        QVERIFY(workspaceWidget.removeComponent("scale-twice", 1));
        QVERIFY(workspaceWidget.project()["components"].toArray().isEmpty());
        workspaceWidget.undo();
        QCOMPARE(workspaceWidget.activeGraph(), graph);
        QCOMPARE(library(workspaceWidget), QStringList{QString("scale-twice@%1").arg(version)});
    }

    void wideComponentVersions()
    {
        const QString file{profile()};
        WorkflowWorkspaceWidgetOptions o{opts(file)};
        o.initialWorkflowData = readFile(example("component.project.json"));
        WorkflowWorkspaceWidget e{o};
        show(e);
        const Object original{e.activeGraph()};
        const qint64 earlierVersion{2147483648};
        const qint64 latestVersion{2147483649};
        Object earlier{readFile(example("scale-twice.component.json"))};
        earlier["version"] = earlierVersion;
        Object latest{earlier};
        latest["version"] = latestVersion;
        latest["title"] = "<b>Scale %2 and %3</b>";
        QVERIFY(e.addComponent(earlier));
        QVERIFY(e.addComponent(latest));

        const QString label{"<b>Scale %2 and %3</b> (scale-twice v2147483649)"};
        QVERIFY(libraryAction(e, "componentInsert", label));
        QVERIFY(libraryAction(e, "componentExport", label));
        QAction* update{componentAction(e, "Update selected from library")};
        QVERIFY(update && update->isEnabled());
        update->trigger();
        const Object updated{e.activeGraph()};
        const Object tool{findNode(updated, "tool")};
        QCOMPARE(tool["component"].toObject(), latest);
        QCOMPARE(tool["algorithm"].toObject()["version"].toInteger(), latestVersion);
        QCOMPARE(updated["edges"], original["edges"]);
        QVERIFY(!update->isEnabled());
        e.undo();
        QCOMPARE(e.activeGraph(), original);
        e.redo();
        QCOMPARE(e.activeGraph(), updated);

        e.undo();
        QCOMPARE(e.activeGraph(), original);
        QAction* remove{libraryAction(e, "componentRemove", label)};
        QVERIFY(remove);
        QString confirmationText;
        Qt::TextFormat confirmationFormat{Qt::AutoText};
        QTimer::singleShot(80, &e,
                           [&]
                           {
                               auto* box{qobject_cast<QMessageBox*>(QApplication::activeModalWidget())};
                               if (box)
                               {
                                   confirmationText = box->text();
                                   confirmationFormat = box->textFormat();
                                   box->button(QMessageBox::Yes)->click();
                               }
                           });
        remove->trigger();
        QVERIFY(confirmationText.contains("<b>Scale %2 and %3</b> version 2147483649"));
        QVERIFY(confirmationText.endsWith("This cannot be undone."));
        QCOMPARE(confirmationFormat, Qt::PlainText);
        QCOMPARE(library(e), QStringList({"scale-twice@1", "scale-twice@2147483648"}));
        QCOMPARE(e.activeGraph(), original);

        WorkflowWorkspaceWidget reopened{opts(file)};
        QCOMPARE(reopened.project(), e.project());
    }

    void componentImportExport()
    {
        QString file{profile()};
        WorkflowWorkspaceWidget e{opts(file)};
        show(e);
        const Object component{readFile(example("scale-twice.component.json"))};
        const Object workspace{e.workspace()};
        QSignalSpy projects{&e, &WorkflowWorkspaceWidget::projectChanged};
        QSignalSpy workspaceChanges{&e, &WorkflowWorkspaceWidget::workspaceChanged};
        QSignalSpy diagnostics{&e, &WorkflowWorkspaceWidget::diagnostic};
        QAction* import{componentAction(e, "Import component…")};
        QVERIFY(import);
        QVERIFY(e.findChild<QMenu*>("componentExport"));
        QVERIFY(!libraryAction(e, "componentExport", "Selected instance")->isEnabled());
        chooseFile(example("scale-twice.component.json"));
        import->trigger();
        QCOMPARE(e.project()["components"].toArray(), Array{component});
        QCOMPARE(projects.size(), 1);
        QCOMPARE(projects.last()[0].toJsonObject(), e.project());
        QCOMPARE(workspaceChanges.size(), 0);
        QCOMPARE(e.workspace(), workspace);
        QCOMPARE(readFile(file)["components"].toArray(), Array{component});
        QVERIFY(!button(e, "Undo")->isEnabled()); // the library is not part of a graph's history
        // The same definition again changes nothing.
        chooseFile(example("scale-twice.component.json"));
        import->trigger();
        QCOMPARE(projects.size(), 1);
        QCOMPARE(diagnostics.size(), 0);
        // Another definition under the same ID and version is refused, and so is another kind of file.
        Object other{component};
        other["title"] = "Something else";
        QString changed{tmp.filePath("changed.component.json")};
        writeFile(changed, other);
        Object before{e.project()};
        Object disk{readFile(file)};
        chooseFile(changed);
        import->trigger();
        QVERIFY(banner(e).contains("already has a different component scale-twice version 1"));
        QCOMPARE(diagnostics.size(), 1);
        chooseFile(example("number.graph.json"));
        import->trigger();
        QVERIFY(banner(e).contains("Expected a version-1 component"));
        QCOMPARE(diagnostics.size(), 2);
        QVERIFY(!e.addComponent(other));
        QCOMPARE(e.project(), before);
        QCOMPARE(readFile(file), disk);
        QCOMPARE(projects.size(), 1);
        // The library entry is exported as the bare definition, unknown keys included.
        Object extended{component};
        extended["id"] = "kept";
        extended["note"] = Object{{"keep", true}};
        QVERIFY(e.addComponent(extended));
        QAction* listed{libraryAction(e, "componentExport", "Scale twice (kept v1)")};
        QVERIFY(listed);
        QString out{tmp.filePath("kept.component.json")};
        chooseFile(out);
        listed->trigger();
        QCOMPARE(readFile(out), extended);
        // Inserting an instance adds its definition back to the library.
        QVERIFY(e.removeComponent("kept", 1));
        QCOMPARE(e.insertComponent(extended), QStringList{"kept"});
        QCOMPARE(library(e), QStringList({"scale-twice@1", "kept@1"}));
        QVERIFY(!e.removeComponent("kept", 1));
        QAction* selectedInstance{libraryAction(e, "componentExport", "Selected instance")};
        QVERIFY(selectedInstance && selectedInstance->isEnabled());
        QString embedded{tmp.filePath("embedded.component.json")};
        chooseFile(embedded);
        selectedInstance->trigger();
        QCOMPARE(readFile(embedded), extended);
        // What was exported comes back through Import, and the project keeps it over save and reopen.
        chooseFile(embedded);
        import->trigger();
        QCOMPARE(library(e), QStringList({"scale-twice@1", "kept@1"}));
        Object saved{e.project()};
        QString path{tmp.filePath("library.project.json")};
        writeFile(path, saved);
        disk = readFile(file);
        disk.remove("autosaveRevision");
        QCOMPARE(disk, projectForFile(saved));
        WorkflowWorkspaceWidget reopened{opts()};
        show(reopened);
        QVERIFY(reopened.loadDocument(readFile(path)));
        QCOMPARE(reopened.project(), saved);
        QVERIFY(libraryAction(reopened, "componentInsert", "Scale twice (kept v1)"));
        QCOMPARE(findNode(reopened.activeGraph(), "kept")["component"].toObject(), extended);
    }

    void graphImportKeepsBothDefinitionsAndTheirIdentity()
    {
        WorkflowWorkspaceWidgetOptions options{opts()};
        const Object definition{readFile(example("scale-twice.component.json"))};
        const Object project{readProject(readFile(example("component.project.json")))};
        options.initialWorkflowData = project;
        const Object original{workspaceOf(project).value("graph").toObject()};
        Object alternate{definition};
        alternate["title"] = "Another scale";
        const Object incoming{graphOf("new-graph", {findNode(original, "source"), instanceNode(alternate, "tool")},
                                      {wire("source", "number", "tool")})};
        WorkflowWorkspaceWidget e{options};
        show(e);
        QVERIFY(e.loadDocument(graphForFile(incoming)));
        const Object renamedGraph{e.activeGraph()};
        const Object tool{findNode(renamedGraph, "tool")};
        QCOMPARE(tool.value("algorithm").toObject(), ref("scale-twice-2"));
        QCOMPARE(componentOf(tool).value("title").toString(), "Another scale");
        QCOMPARE(library(e), QStringList({"scale-twice@1", "scale-twice-2@1"}));
        QCOMPARE(renamedGraph.value("edges"), incoming.value("edges"));
        QVERIFY(banner(e).contains("scale-twice is now scale-twice-2"));
        QVERIFY(e.loadDocument(graphForFile(incoming)));
        QCOMPARE(e.activeGraph(), renamedGraph);
        QCOMPARE(library(e), QStringList({"scale-twice@1", "scale-twice-2@1"}));
        QVERIFY(banner(e).contains("scale-twice is now scale-twice-2"));
        e.setInputContext({{"revision", 2}});
        QVERIFY(banner(e).contains("scale-twice is now scale-twice-2"));
        e.undo();
        QCOMPARE(e.activeGraph(), original);
        QVERIFY(banner(e).isEmpty());
        e.redo();
        QCOMPARE(e.activeGraph(), renamedGraph);
        QCOMPARE(library(e), QStringList({"scale-twice@1", "scale-twice-2@1"}));
        QVERIFY(banner(e).isEmpty());
    }

    void creatingAComponentReservesIdsUsedByOtherGraphs()
    {
        const Object definition{readFile(example("scale-twice.component.json"))};
        Object unresolved{instanceNode(definition, "tool")};
        unresolved.remove("component");
        WorkflowWorkspaceWidgetOptions options{opts()};
        options.initialWorkflowData = twoGraphs(graphOf("missing", {unresolved}, {}));
        options.initialWorkflowData.remove("components");
        WorkflowWorkspaceWidget e{options};
        show(e);
        const Object withoutLibrary{e.project()};
        QVERIFY(!e.removeComponent("unknown", 1));
        QCOMPARE(e.project(), withoutLibrary);
        QVERIFY(e.setActiveGraph("second"));
        const QStringList chosen{"source"};
        const Object choice{componentCandidates(e.activeGraph(), options.registry, chosen)};
        const QString created{e.createComponent(chosen, "Scale twice", choice)};
        QVERIFY(!created.isEmpty());
        QCOMPARE(componentOf(findNode(e.activeGraph(), created)).value("id").toString(), "scale-twice-2");
        QVERIFY(e.setActiveGraph("missing"));
        QVERIFY(banner(e).contains("missing component scale-twice@1"));
        QCOMPARE(componentOf(findNode(e.activeGraph(), "tool")), Object{});
        const Object before{e.project()};
        QVERIFY(!e.removeComponent("scale-twice-2", 1));
        QVERIFY(banner(e).contains("scale-twice-2 version 1 is used in second"));
        QCOMPARE(e.project(), before);
    }

    void importingAMissingDefinitionRepairsAndExportsTheGraph()
    {
        const QString recovery{profile()};
        const Object definition{readFile(example("scale-twice.component.json"))};
        const Object project{readProject(readFile(example("component.project.json")))};
        const Object portable{graphForFile(workspaceOf(project).value("graph").toObject())};
        Object missing{portable};
        missing.remove("components");
        WorkflowWorkspaceWidgetOptions options{opts(recovery)};
        options.initialWorkflowData = missing;
        WorkflowWorkspaceWidget e{options};
        show(e);
        QVERIFY(banner(e).contains("missing component scale-twice@1"));
        auto* run{e.findChild<QPushButton*>("run")};
        QVERIFY(run && !run->isEnabled());
        QVERIFY(e.addComponent(definition));
        QVERIFY(run->isEnabled());
        QVERIFY(banner(e).isEmpty());
        QCOMPARE(componentOf(findNode(e.activeGraph(), "tool")), definition);
        QVERIFY(!e.removeComponent("scale-twice", 1));

        const QString inputPath{tmp.filePath("Portable component graph.json")};
        writeFile(inputPath, portable);
        auto* workflows{e.findChild<QMenu*>("workflowMenu")};
        QVERIFY(workflows);
        QAction* importGraph{entry(workflows, "Import graph JSON…")};
        QVERIFY(importGraph);
        chooseFile(inputPath);
        importGraph->trigger();
        QCOMPARE(readFile(recovery + ".workflows.json").value("Portable component graph").toObject(), portable);

        QSignalSpy finished{&e, &WorkflowWorkspaceWidget::finished};
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 10000);
        QCOMPARE(output(e, "tool").toInt(), 42);
        const auto exportFile{[&](QMenu* menu, const QString& actionName, const QString& fileName)
                              {
                                  QAction* action{entry(menu, actionName)};
                                  if (!action)
                                      return Object{};
                                  const QString outputPath{tmp.filePath(fileName)};
                                  chooseFile(outputPath);
                                  action->trigger();
                                  return readFile(outputPath);
                              }};
        auto* fileButton{e.findChild<QPushButton*>("fileButton")};
        QVERIFY(fileButton && fileButton->menu());
        QMenu* fileMenu{fileButton->menu()};
        QCOMPARE(exportFile(workflows, "Export graph JSON…", "component-graph.json"), portable);
        QCOMPARE(exportFile(fileMenu, "Export workspace JSON…", "component-workspace.json").value("graph").toObject(),
                 portable);
        QCOMPARE(exportFile(fileMenu, "Export run diagnostics…", "component-run.json").value("graph").toObject(),
                 portable);
        const Object disk{exportFile(fileMenu, "Save project…", "component-project.json")};
        QCOMPARE(disk.value("projectVersion").toInt(), 2);
        QCOMPARE(disk.value("components").toArray(), Array{definition});
        QCOMPARE(disk.value("graphs").toArray(), Array{missing});
        QCOMPARE(readFile(recovery).value("graphs").toArray(), Array{missing});
        WorkflowWorkspaceWidget restored{opts(recovery)};
        QCOMPARE(restored.activeGraph(), e.activeGraph());
        QVERIFY(entry(restored.findChild<QMenu*>("workflowMenu"), "Portable component graph"));
    }
};

static const TestArea<ComponentTests> area{"components"};
#include "components.moc"
