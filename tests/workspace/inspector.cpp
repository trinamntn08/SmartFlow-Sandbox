#include "support.h"
#include "../../src/workspace/ui/displayText.h"
#include "../../src/workspace/ui/parameterForm.h"
#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <smartflow/validation.h>
#include <QScopeGuard>
#include <QtWidgets>
#include <memory>
#include <stdexcept>

using namespace smartflow;

/// @brief The selected step's method, parameters and inputs.
class InspectorTests final : public WorkspaceTest
{
    Q_OBJECT

    static QString refused()
    {
        return "Value is outside the allowed range.";
    }

  private slots:

    void hostSelectionPreservesHistoryAndRun()
    {
        WorkflowWorkspaceWidgetOptions options{lab()};
        options.initialWorkflowData = Object{{"workspaceVersion", 1},
                                             {"graph", graphOf("select",
                                                               {node("source", "lab.tally", "only", {{"value", 7}}),
                                                                node("hold", "lab.hold", "only", {{"value", 1}})},
                                                               {})},
                                             {"selection", "source"}};
        WorkflowWorkspaceWidget e{std::move(options)};
        show(e);
        setParam(e, "value", "11");
        e.undo();
        QVERIFY(!button(e, "Undo")->isEnabled());
        QVERIFY(button(e, "Redo")->isEnabled());
        const Object graph{e.activeGraph()};
        held = true;
        const auto release{qScopeGuard([&] { held = false; })};
        e.setLiveUpdates(true);
        QVERIFY(reaches(e, "hold", "running"));
        const QJsonValue runId{e.lastRun().value("id")};
        QSignalSpy invalidations{&e, &WorkflowWorkspaceWidget::lastRunInvalidated};
        QSignalSpy finished{&e, &WorkflowWorkspaceWidget::finished};
        QSignalSpy selections{&e, &WorkflowWorkspaceWidget::selectionChanged};
        QSignalSpy workspaces{&e, &WorkflowWorkspaceWidget::workspaceChanged};
        QSignalSpy projects{&e, &WorkflowWorkspaceWidget::projectChanged};

        QCOMPARE(e.workspace().value("selection").toString(), "source");
        QVERIFY(e.selectNode("hold"));
        QCOMPARE(e.workspace().value("selection").toString(), "hold");
        QLineEdit* field{e.findChild<QScrollArea*>()->widget()->findChild<QLineEdit*>("param-value")};
        QVERIFY(field);
        QCOMPARE(field->text(), "1");
        QCOMPARE(e.activeGraph(), graph);
        QCOMPARE(selections.size(), 1);
        QCOMPARE(selections.first().first().toString(), "hold");
        QCOMPARE(workspaces.size(), 1);
        QCOMPARE(projects.size(), 1);

        QVERIFY(e.selectNode("hold"));
        QVERIFY(!e.selectNode({}));
        QVERIFY(!e.selectNode("missing"));
        QCOMPARE(e.workspace().value("selection").toString(), "hold");
        QCOMPARE(selections.size(), 1);
        QCOMPARE(workspaces.size(), 1);
        QCOMPARE(projects.size(), 1);
        QVERIFY(!button(e, "Undo")->isEnabled());
        QVERIFY(button(e, "Redo")->isEnabled());
        QVERIFY(e.liveUpdates());
        QCOMPARE(e.lastRun().value("id"), runId);
        QCOMPARE(e.lastRun().value("phase").toString(), "running");
        QCOMPARE(invalidations.size(), 0);

        held = false;
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 5000);
        QTest::qWait(150);
        QCOMPARE(finished.size(), 1);
        QCOMPARE(e.lastRun().value("id"), runId);
        QCOMPARE(e.lastRun().value("phase").toString(), "complete");
        QCOMPARE(e.lastRun().value("outputs").toObject().value("source").toInt(), 7);
        e.redo();
        QCOMPARE(findNode(e.activeGraph(), "source").value("params").toObject().value("value").toInt(), 11);
    }

    void hostSelectionPreservesFocusedParameterDraft_data()
    {
        QTest::addColumn<bool>("commit");
        QTest::newRow("commit") << true;
        QTest::newRow("cancel") << false;
    }

    void hostSelectionPreservesFocusedParameterDraft()
    {
        QFETCH(bool, commit);
        WorkflowWorkspaceWidget e{opts()};
        show(e);
        setParam(e, "factor", "5");
        e.undo();
        QCOMPARE(e.workspace().value("selection").toString(), "scale");
        QVERIFY(!button(e, "Undo")->isEnabled());
        QVERIFY(button(e, "Redo")->isEnabled());

        QLineEdit* field{e.findChild<QScrollArea*>()->widget()->findChild<QLineEdit*>("param-factor")};
        QVERIFY(field);
        field->setFocus();
        field->selectAll();
        QTest::keyClicks(field, "4");
        QVERIFY(field->hasFocus() && field->isModified());
        const Object graph{e.activeGraph()};
        const Object project{e.project()};
        QSignalSpy selections{&e, &WorkflowWorkspaceWidget::selectionChanged};
        QSignalSpy workspaces{&e, &WorkflowWorkspaceWidget::workspaceChanged};
        QSignalSpy projects{&e, &WorkflowWorkspaceWidget::projectChanged};
        QSignalSpy invalidations{&e, &WorkflowWorkspaceWidget::lastRunInvalidated};

        QVERIFY(e.selectNode("scale"));
        QVERIFY(!e.selectNode("missing"));
        QVERIFY(!e.selectNode("source"));
        QCOMPARE(e.activeGraph(), graph);
        QCOMPARE(e.project(), project);
        QVERIFY(field->hasFocus() && field->isModified());
        QCOMPARE(field->text(), "4");
        QCOMPARE(selections.size(), 0);
        QCOMPARE(workspaces.size(), 0);
        QCOMPARE(projects.size(), 0);
        QCOMPARE(invalidations.size(), 0);
        QVERIFY(!button(e, "Undo")->isEnabled());
        QVERIFY(button(e, "Redo")->isEnabled());

        if (commit)
        {
            QTest::keyClick(field, Qt::Key_Return);
            QCOMPARE(findNode(e.activeGraph(), "scale").value("params").toObject().value("factor").toInt(), 4);
            QVERIFY(button(e, "Undo")->isEnabled());
            QVERIFY(!button(e, "Redo")->isEnabled());
        }
        else
        {
            QTest::keyClick(field, Qt::Key_Z, Qt::ControlModifier);
            QCOMPARE(field->text(), "3");
            QVERIFY(!field->isModified());
            QCOMPARE(e.activeGraph(), graph);
            QVERIFY(!button(e, "Undo")->isEnabled());
            QVERIFY(button(e, "Redo")->isEnabled());
        }
        QVERIFY(e.selectNode("source"));
        QCOMPARE(e.workspace().value("selection").toString(), "source");
        QCOMPARE(selections.size(), 1);
        if (commit)
        {
            e.undo();
            QCOMPARE(e.activeGraph(), graph);
            QVERIFY(!button(e, "Undo")->isEnabled());
        }
    }

    void hostSelectionRejectsAmbiguousIds()
    {
        WorkflowWorkspaceWidgetOptions options{opts()};
        Object graph{options.initialWorkflowData.value("graph").toObject()};
        auto nodes = graph.value("nodes").toArray();
        QVERIFY(!nodes.isEmpty());
        const auto duplicate = nodes.last().toObject();
        QCOMPARE(duplicate.value("id").toString(), "scale");
        QVERIFY(duplicate.value("stepType").isObject());
        nodes.append(duplicate);
        graph["nodes"] = nodes;
        options.initialWorkflowData["graph"] = graph;
        options.initialWorkflowData["selection"] = "scale";
        WorkflowWorkspaceWidget e{std::move(options)};
        QCOMPARE(e.workspace().value("selection").toString(), "scale");
        QSignalSpy selections{&e, &WorkflowWorkspaceWidget::selectionChanged};
        const Object before{e.project()};

        QVERIFY(!e.selectNode("scale"));
        QCOMPARE(e.project(), before);
        QVERIFY(e.selectNode("source"));
        QCOMPARE(e.workspace().value("selection").toString(), "source");
        QVERIFY(!e.selectNode("scale"));
        QCOMPARE(e.workspace().value("selection").toString(), "source");
        QCOMPARE(selections.size(), 1);
    }

    void wireAndInspector()
    {
        WorkflowWorkspaceWidget e{opts()};
        show(e);
        QWidget* c{canvas(e)};
        Object initial{e.activeGraph()};
        QJsonValue wires{initial["edges"]};
        // Existing connected input -> its own input from the scale output would form a cycle.
        QTest::mouseClick(c, Qt::LeftButton, {}, QPoint(331, 71));
        QTest::mouseClick(c, Qt::LeftButton, {}, QPoint(191, 71));
        QCOMPARE(e.activeGraph()["edges"], wires);
        QVERIFY(e.findChild<QLabel*>("banner")->text().contains("cycle"));
        auto combo{[&](QString label)
                   {
                       for (QComboBox* box : e.findChildren<QComboBox*>())
                           if (box->isVisible() && box->accessibleName() == label)
                               return box;
                       return static_cast<QComboBox*>(nullptr);
                   }};
        QComboBox* method{combo("Method")};
        QVERIFY(method);
        method->setCurrentIndex(1);
        emit method->activated(1);
        QCOMPARE(findNode(e.activeGraph(), "scale")["algorithm"].toObject()["id"].toString(), "multiply-native");
        QCOMPARE(e.activeGraph()["edges"], wires);
        QLineEdit* field{e.findChild<QScrollArea*>()->widget()->findChild<QLineEdit*>("param-factor")};
        QVERIFY(field);
        field->setFocus();
        field->selectAll();
        QTest::keyClicks(field, "nope");
        QTest::keyClick(field, Qt::Key_Return);
        QCOMPARE(findNode(e.activeGraph(), "scale")["params"].toObject()["factor"].toInt(), 3);
        bool hasError{false};
        for (QLabel* l : e.findChildren<QLabel*>())
            hasError |= l->isVisible() && l->text() == "Enter a number.";
        QVERIFY(hasError);
        QComboBox* input{combo("number input")};
        QVERIFY(input);
        input->setCurrentIndex(0);
        emit input->activated(0);
        QVERIFY(e.activeGraph()["edges"].toArray().isEmpty());
        drag(c, {161, 71}, {191, 71});
        QCOMPARE(e.activeGraph()["edges"], wires);
    }

    void inspectorAndCanvasUseSavedConnectionIdentity_data()
    {
        QTest::addColumn<int>("extensions");
        QTest::newRow("source-only") << 1;
        QTest::newRow("destination-only") << 2;
        QTest::newRow("method-only") << 4;
        QTest::newRow("combined") << 7;
    }

    void inspectorAndCanvasUseSavedConnectionIdentity()
    {
        QFETCH(int, extensions);
        Object edge{wire("source", "number", "scale")};
        auto source{edge["from"].toObject()};
        auto target{edge["to"].toObject()};
        if (extensions & 1)
            source["source-extension"] = "source note";
        if (extensions & 2)
            target["target-extension"] = "target note";
        edge["from"] = source;
        edge["to"] = target;
        edge["edge-extension"] = "connection note";
        Object scale{node("scale", "number.scale", "multiply-python")};
        auto method{scale["algorithm"].toObject()};
        if (extensions & 4)
            method["definition-extension"] = "method note";
        scale["algorithm"] = method;
        const Object graph{
            graphOf("annotations",
                    {node("source", "number.source", "constant"), node("alternate", "number.source", "constant"), scale,
                     node("spare", "number.scale", "multiply-native")},
                    {edge})};
        WorkflowWorkspaceWidgetOptions options{opts()};
        options.initialWorkflowData["graph"] = graph;
        options.initialWorkflowData["positions"] = Object{{"source", Object{{"x", 20}, {"y", 20}}},
                                                          {"alternate", Object{{"x", 20}, {"y", 145}}},
                                                          {"scale", Object{{"x", 260}, {"y", 20}}},
                                                          {"spare", Object{{"x", 260}, {"y", 145}}}};
        options.initialWorkflowData["viewport"] = Object{{"x", 0}, {"y", 0}, {"scale", 1}};
        WorkflowWorkspaceWidget workspaceWidget{std::move(options)};
        show(workspaceWidget);
        const auto combo{[&workspaceWidget](const QString& name) -> QComboBox*
                         {
                             for (QComboBox* choice : workspaceWidget.findChildren<QComboBox*>())
                                 if (choice->isVisible() && choice->accessibleName() == name)
                                     return choice;
                             return nullptr;
                         }};
        QComboBox* methodBox{combo("Method")};
        QComboBox* input{combo("number input")};
        QVERIFY(methodBox && input);
        QCOMPARE(methodBox->currentData().toJsonObject(), ref("multiply-python"));
        QCOMPARE(input->currentData().toJsonObject(), endpoint("source", "number"));
        QSignalSpy changes{&workspaceWidget, &WorkflowWorkspaceWidget::workspaceChanged};
        emit methodBox->activated(methodBox->currentIndex());
        emit input->activated(input->currentIndex());
        QCOMPARE(workspaceWidget.activeGraph(), graph);
        QCOMPARE(changes.size(), 0);

        QWidget* graphCanvas{canvas(workspaceWidget)};
        drag(graphCanvas, {448, 79}, {260, 79});
        QCOMPARE(workspaceWidget.activeGraph(), graph);
        QVERIFY(banner(workspaceWidget).contains("cycle"));
        QCOMPARE(changes.size(), 0);
        const Object alternate{endpoint("alternate", "number")};
        const int alternative{input->findData(alternate)};
        QVERIFY(alternative > 0);
        emit input->activated(alternative);
        const Object switched{{"from", alternate}, {"to", target}};
        QCOMPARE(workspaceWidget.activeGraph()["edges"].toArray(), Array{switched});
        workspaceWidget.undo();
        QCOMPARE(workspaceWidget.activeGraph(), graph);

        drag(graphCanvas, {260, 79}, {260, 204});
        const Object reconnected{{"from", source}, {"to", endpoint("spare", "number")}};
        QCOMPARE(workspaceWidget.activeGraph()["edges"].toArray(), Array{reconnected});
        workspaceWidget.undo();
        QCOMPARE(workspaceWidget.activeGraph(), graph);
    }

    void addAndInspectWideVersions()
    {
        const Object stepTypeReference{{"id", "wide.source"}, {"version", qint64{2147483648}}};
        const Object firstReference{{"id", "wide"}, {"version", qint64{2147483649}}};
        const Object secondReference{{"id", "wide"}, {"version", qint64{2147483650}}};
        Method first{"wide", "Wide first", {}, [](const Invocation&) { return 7; }};
        first.version = 2147483649;
        Method second{"wide", "Wide second", {}, [](const Invocation&) { return 13; }};
        second.version = 2147483650;
        Step step{numberStep("wide.source", "Wide source", {}, {first, second})};
        step.version = 2147483648;

        WorkflowWorkspaceWidgetOptions o{opts()};
        o.initialWorkflowData = graphOf("numbers", {node("source", "number.source", "constant")}, {});
        o.registry.add(step);
        WorkflowWorkspaceWidget e{o};
        show(e);

        QComboBox* choices{nullptr};
        for (QComboBox* candidate : e.findChildren<QComboBox*>())
            if (candidate->findText("Wide source") >= 0)
                choices = candidate;
        QVERIFY(choices);
        choices->setCurrentText("Wide source");
        QPushButton* add{button(e, "Add node")};
        QVERIFY(add && add->isEnabled());
        QTest::mouseClick(add, Qt::LeftButton);

        Object wide{findNode(e.activeGraph(), "wide-source")};
        QCOMPARE(wide["stepType"].toObject(), stepTypeReference);
        QCOMPARE(wide["algorithm"].toObject(), firstReference);
        QComboBox* method{combo(e, "Method")};
        QVERIFY(method);
        QCOMPARE(method->currentText(), "Wide first");
        method->setFocus();
        QTest::keyClick(method, Qt::Key_Down);
        QCOMPARE(findNode(e.activeGraph(), "wide-source")["algorithm"].toObject(), secondReference);
        e.undo();
        QCOMPARE(findNode(e.activeGraph(), "wide-source"), wide);
        e.redo();
        QCOMPARE(findNode(e.activeGraph(), "wide-source")["algorithm"].toObject(), secondReference);

        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 10000);
        QCOMPARE(output(e, "wide-source").toInt(), 13);
    }

    void inspectorEnterKeepsFocus()
    {
        WorkflowWorkspaceWidget e{opts()};
        show(e);
        QScrollArea* inspector{e.findChild<QScrollArea*>()};
        QVERIFY(inspector);
        const auto factorField{[&] { return inspector->widget()->findChild<QLineEdit*>("param-factor"); }};
        const auto factor{[&] { return findNode(e.activeGraph(), "scale")["params"].toObject()["factor"].toInt(); }};
        QLineEdit* field{factorField()};
        QVERIFY(field);
        QSignalSpy changes{&e, &WorkflowWorkspaceWidget::workspaceChanged};

        field->setFocus();
        field->selectAll();
        QTest::keyClicks(field, "4");
        QTest::keyClick(field, Qt::Key_Return);
        QCOMPARE(factor(), 4);
        QCOMPARE(QApplication::focusWidget(), factorField());

        field = factorField();
        field->selectAll();
        QTest::keyClicks(QApplication::focusWidget(), "5");
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
        QCOMPARE(factor(), 5);
        QCOMPARE(QApplication::focusWidget(), factorField());
        QCOMPARE(changes.size(), 2);

        // A clean field uses document history, and a draft still has its own undo and redo.
        QTest::keyClick(factorField(), Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(factor(), 4);
        QCOMPARE(QApplication::focusWidget(), factorField());
        QTest::keyClick(factorField(), Qt::Key_Y, Qt::ControlModifier);
        QCOMPARE(factor(), 5);
        QCOMPARE(QApplication::focusWidget(), factorField());
        QCOMPARE(changes.size(), 4);

        field = factorField();
        field->selectAll();
        QTest::keyClicks(field, "6");
        QTest::keyClick(field, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(field->text(), "5");
        QTest::keyClick(field, Qt::Key_Y, Qt::ControlModifier);
        QCOMPARE(field->text(), "6");
        QCOMPARE(factor(), 5);
        QCOMPARE(changes.size(), 4);

        // A click can commit text while leaving the keyboard on its destination.
        QWidget* c{canvas(e)};
        QTest::mouseClick(c, Qt::LeftButton, {}, QPoint(228, 35));
        QCOMPARE(factor(), 6);
        QCOMPARE(QApplication::focusWidget(), c);
        QCOMPARE(changes.size(), 5);
        e.undo();
        QCOMPARE(factor(), 5);
        QCOMPARE(factorField()->text(), "5");
        QCOMPARE(QApplication::focusWidget(), c);
    }

    void parameterTextIsParsed()
    {
        const Parameter number{"count", {}, Number{3, 1, 10}};
        QCOMPARE(parseParameter(number, "2.5").value, QJsonValue(2.5));
        QCOMPARE(parseParameter(number, "2.5").issue, QString());
        for (const QString& text : {"", "three", "1,5", "nan", "inf"})
            QCOMPARE(parseParameter(number, text).issue, QString("Enter a number."));
        for (const QString& text : {"0", "10.01"})
            QCOMPARE(parseParameter(number, text).issue, QString("Value is outside the allowed range."));

        const Parameter text{"title", {}, Text{"name"}};
        QCOMPARE(parseParameter(text, "42").value, QJsonValue("42"));
        QCOMPARE(parseParameter(text, "").value, QJsonValue(""));
        QCOMPARE(parseParameter(text, "").issue, QString());

        const Parameter list{"list", {}, Json{Array{1, 2}}};
        QCOMPARE(parseParameter(list, "[3, 4]").value, QJsonValue(Array{3, 4}));
        QCOMPARE(parseParameter(list, "{\"a\": null}").value, QJsonValue(Object{{"a", QJsonValue()}}));
        for (const QString& input : {"", "[3", "1, 2", "word"})
            QCOMPARE(parseParameter(list, input).issue, QString("Enter a JSON value."));
    }

    void parameterFormAgreesWithValidation()
    {
        // The form and validate() each apply the declared range. A number one of them accepts and the other
        // refuses would be saved and then stop the graph, or be impossible to enter.
        const QList<Number> ranges{{3}, {3, 1}, {3, {}, 10}, {3, 1, 10}, {0.5, -0.25, 0.75}, {3, {}, {}, true}};
        const QStringList numbers{"-1e300", "-1",   "-0.2500001", "-0.25", "0",         "0.75",
                                  "0.7501", "0.99", "1",          "10",    "10.000001", "1e300"};
        for (const Number& range : ranges)
        {
            Registry registry;
            const Parameter amount{"amount", {}, range};
            registry.add(
                numberStep("test.range", {}, {}, {{"only", {}, {amount}, [](const Invocation&) { return 0; }}}));
            for (const QString& number : numbers)
            {
                const Object graph{
                    graphOf("range", {node("step", "test.range", "only", {{"amount", number.toDouble()}})}, {})};
                QVERIFY2(parseParameter(amount, number).issue.isEmpty() == validate(graph, registry).isEmpty(),
                         qPrintable(QString("%1 between %2 and %3")
                                        .arg(number)
                                        .arg(range.min.value_or(-qInf()))
                                        .arg(range.max.value_or(qInf()))));
            }
        }
    }

    void integerDraftRestoresSavedValue()
    {
        QWidget panel;
        QVBoxLayout layout{&panel};
        QList<QJsonValue> commits;
        const Parameter count{"count", "Count", Number{3, 1, 10, true}};
        ParameterForm form{layout,
                           {count},
                           {},
                           "test-",
                           ParameterForm::Undo::ThenWorkspace,
                           [&](QString, QJsonValue value, bool) { commits << value; },
                           &panel};
        panel.show();
        QVERIFY(QTest::qWaitForWindowActive(&panel));
        auto field{qobject_cast<QLineEdit*>(form.editors().first())};
        QVERIFY(field);
        field->setFocus();
        field->selectAll();
        QTest::keyClicks(field, "3.5");
        QCOMPARE(field->text(), "3.5");
        QTest::keyClick(field, Qt::Key_Return);
        QVERIFY(commits.isEmpty());
        QCOMPARE(field->text(), "3");
        QCOMPARE(field->accessibleDescription(), "Enter an integer. Previous value restored.");
        QVERIFY(field->hasFocus());
        field->selectAll();
        QTest::keyClicks(field, "5");
        QTest::keyClick(field, Qt::Key_Return);
        QCOMPARE(commits, QList<QJsonValue>{5});
        QCOMPARE(field->accessibleDescription(), "Enter an integer.");
        form.show({{"count", 7}});
        field->selectAll();
        QTest::keyClicks(field, "6.5");
        ParameterForm::commitFocusedDraft(panel);
        QCOMPARE(commits, QList<QJsonValue>{5});
        QCOMPARE(field->text(), "7");
        QCOMPARE(field->accessibleDescription(), "Enter an integer. Previous value restored.");
    }

    void parameterFormReportsAcceptedValues()
    {
        const QList<Parameter> parameters{
            {"on", {}, Toggle{}}, {"size", "Amount", Number{1}}, {"count", "Amount", Number{3, {}, 10}}};
        QWidget panel;
        QVBoxLayout layout{&panel};
        QList<Object> commits;
        auto form{std::make_unique<ParameterForm>(
            layout, parameters, Object{{"count", 4}}, "test-", ParameterForm::Undo::FieldOnly,
            [&](QString name, QJsonValue value, bool keepFocus) {
                commits << Object{{"name", name}, {"value", value}, {"keepFocus", keepFocus}};
            })};
        panel.show();
        QVERIFY(QTest::qWaitForWindowActive(&panel));
        const QList<QWidget*> editors{form->editors()};
        QCOMPARE(editors.size(), 3);
        // The fields follow the declared order.
        auto on{qobject_cast<QCheckBox*>(editors[0])};
        auto size{qobject_cast<QLineEdit*>(editors[1])};
        auto count{qobject_cast<QLineEdit*>(editors[2])};
        QVERIFY(count && on && size);
        QCOMPARE(count->objectName(), "test-count");
        QCOMPARE(count->accessibleName(), "Amount (count)");
        QCOMPARE(on->accessibleName(), "on");
        QCOMPARE(count->text(), "4");
        QCOMPARE(size->text(), "1");

        count->setFocus();
        count->selectAll();
        QTest::keyClicks(count, "11");
        QTest::keyClick(count, Qt::Key_Return);
        QVERIFY(commits.isEmpty());
        QCOMPARE(count->accessibleDescription(), "Value is outside the allowed range.");
        QCOMPARE(size->accessibleDescription(), "");
        // A refused draft survives a new saved value, and the other fields follow it.
        form->show({{"count", 6}, {"on", true}, {"size", 8}});
        QCOMPARE(count->text(), "11");
        QCOMPARE(count->accessibleDescription(), "Value is outside the allowed range.");
        QVERIFY(on->isChecked());
        QCOMPARE(size->text(), "8");
        QVERIFY(commits.isEmpty());
        count->selectAll();
        QTest::keyClicks(count, "7");
        QTest::keyClick(count, Qt::Key_Return);
        QCOMPARE(commits, (QList<Object>{{{"name", "count"}, {"value", 7}, {"keepFocus", true}}}));
        QCOMPARE(count->accessibleDescription(), "");
        form->show({{"count", 7}});
        QVERIFY(!on->isChecked());
        QCOMPARE(size->text(), "1");
        on->click();
        QCOMPARE(commits.size(), 2);
        QCOMPARE(commits.last(), (Object{{"name", "on"}, {"value", true}, {"keepFocus", false}}));

        // The fields outlive the form, and what they report then goes nowhere.
        count->selectAll();
        QTest::keyClicks(count, "9");
        form.reset();
        QTest::keyClick(count, Qt::Key_Return);
        size->setFocus();
        on->click();
        QCOMPARE(commits.size(), 2);
    }

    void refusedValueDescribesItsField()
    {
        // The message is in a label of its own below the field, so a screen reader gets it from the field.
        const Parameter amount{"amount", {}, Number{3, 1, 10}};
        QWidget panel;
        QVBoxLayout layout{&panel};
        ParameterForm form{layout, {amount}, {}, "test-", ParameterForm::Undo::FieldOnly, [](auto...) {}};
        panel.show();
        auto field{qobject_cast<QLineEdit*>(form.editors().first())};
        QVERIFY(field);
        const auto enter{[&](const QString& text)
                         {
                             field->selectAll();
                             QTest::keyClicks(field, text);
                             QTest::keyClick(field, Qt::Key_Return);
                             const QAccessibleInterface* seen{QAccessible::queryAccessibleInterface(field)};
                             return seen->text(QAccessible::Description);
                         }};
        QCOMPARE(enter("11"), QString("Value is outside the allowed range."));
        QCOMPARE(enter("many"), QString("Enter a number."));
        QCOMPARE(enter("4"), QString());
        // Undo in the field takes the refused text back, and its message goes too.
        form.show({{"amount", 5}});
        for (const bool enterAgain : {true, false})
        {
            QCOMPARE(enter("12"), QString("Value is outside the allowed range."));
            while (field->isModified())
                field->undo();
            QCOMPARE(field->text(), "5");
            if (enterAgain)
                QTest::keyClick(field, Qt::Key_Return);
            else
                form.show({{"amount", 6}});
            QCOMPARE(field->accessibleDescription(), QString());
        }
        QCOMPARE(field->text(), "6");
    }

    void panelTabStopsHaveNames()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        o.initialWorkflowData = sourceGraph("names", 7);
        WorkflowWorkspaceWidget e{o};
        show(e);
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        e.start(); // the Gantt shows its rows and tools after a run
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QStringList panels;
        QStringList unnamed;
        for (QFrame* panel : e.findChildren<QFrame*>("panel"))
        {
            panels << panel->findChild<QLabel*>("panelTitle")->text();
            for (QWidget* control : panel->findChildren<QWidget*>())
                if (control->isVisible() && control->focusPolicy() & Qt::TabFocus &&
                    QAccessible::queryAccessibleInterface(control)->text(QAccessible::Name).isEmpty())
                    unnamed << QString("%1 %2 in %3")
                                   .arg(control->metaObject()->className(), control->objectName(), panels.last());
        }
        QCOMPARE(panels.size(), 4);
        QCOMPARE(unnamed.join(", "), QString());
    }

    void validationFollowsGraphEdits()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        Object disconnected{o.initialWorkflowData["graph"].toObject()};
        disconnected["edges"] = Array{};
        Object workspace{o.initialWorkflowData};
        workspace["graph"] = disconnected;
        WorkflowWorkspaceWidget e{o};
        show(e);
        QSignalSpy diagnostics{&e, &WorkflowWorkspaceWidget::diagnostic};
        const auto lastDiagnostic{[&] { return diagnostics.last().first().toString(); }};
        QVERIFY(e.loadDocument(workspace));
        QCOMPARE(diagnostics.size(), 1);
        QPushButton* run{e.findChild<QPushButton*>("run")};
        QVERIFY(run && !run->isEnabled());
        const QString original{lastDiagnostic()};
        QCOMPARE(original, "scale: connect input number.");

        // A validation pass constructs fresh diagnostic text. Retained copies make sharing visible
        // through the existing signal, even when a new validation pass produces the same text.
        const auto reusesValidation{[&](const auto& change)
                                    {
                                        const qsizetype count{diagnostics.size()};
                                        change();
                                        QCOMPARE(diagnostics.size(), count + 1);
                                        const QString message{lastDiagnostic()};
                                        QCOMPARE(message, original);
                                        QVERIFY(message.isSharedWith(original));
                                    }};

        QWidget* c{canvas(e)};
        reusesValidation([&] { QTest::mouseClick(c, Qt::LeftButton, {}, QPoint(45, 35)); });
        QCOMPARE(e.workspace()["selection"].toString(), "source");
        reusesValidation([&] { wheel(c, {250, 140}); });
        reusesValidation([&] { QTest::keyClick(c, Qt::Key_Left); });
        QComboBox* panel{combo(e, "Viewer display")};
        QVERIFY(panel);
        const int shown{panel->findData("inspector")};
        QVERIFY(shown >= 0);
        reusesValidation([&] { emit panel->activated(shown); });
        QCOMPARE(e.workspace()["panels"].toArray()[1].toString(), "inspector");
        reusesValidation([&] { e.setInputContext({{"offset", 4}}); });
        reusesValidation([&] { e.setUseMode(true); });
        reusesValidation([&] { e.setUseMode(false); });
        reusesValidation([&] { e.start(); });
        QVERIFY(e.lastRun().isEmpty());

        diagnostics.clear();
        setParam(e, "value", "11");
        QCOMPARE(findNode(e.activeGraph(), "source")["params"].toObject()["value"].toInt(), 11);
        QCOMPARE(diagnostics.size(), 1);
        const QString edited{lastDiagnostic()};
        QCOMPARE(edited, original);
        QVERIFY(!edited.isSharedWith(original));
        e.undo();
        QCOMPARE(e.activeGraph(), disconnected);
        QCOMPARE(diagnostics.size(), 2);
        const QString undone{lastDiagnostic()};
        QCOMPARE(undone, original);
        QVERIFY(!undone.isSharedWith(edited));

        QVERIFY(e.addGraph(sourceGraph("second", 5)));
        QVERIFY(run->isEnabled());
        QVERIFY(banner(e).isEmpty());
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 10000);
        QCOMPARE(output(e, "source").toInt(), 5);
        diagnostics.clear();
        QVERIFY(e.setActiveGraph("number-scale"));
        QVERIFY(!run->isEnabled());
        QCOMPARE(diagnostics.size(), 1);
        QCOMPARE(lastDiagnostic(), original);
        QVERIFY(!lastDiagnostic().isSharedWith(undone));
    }

    void registryTextUsesNativeLabels()
    {
        const QString label{"<b>Factor</b>"};
        const QString issue{"Unexpected <b>input</b>."};
        WorkflowWorkspaceWidgetOptions options;
        const auto refuse{[issue](const Invocation&) -> QJsonValue { throw std::runtime_error(issue.toStdString()); }};
        options.registry.add(
            numberStep("test.plain-text", {}, {}, {{"only", {}, {{"factor", label, Number{3}}}, refuse}}));
        options.initialWorkflowData = graphOf("plain-text", {node("step", "test.plain-text", "only")}, {});
        WorkflowWorkspaceWidget workspaceWidget{options};
        show(workspaceWidget);

        QLabel* parameter{nullptr};
        for (QLabel* candidate : workspaceWidget.findChildren<QLabel*>())
            if (candidate->text() == label && candidate->isVisible())
                parameter = candidate;
        QVERIFY(parameter);
        QCOMPARE(parameter->textFormat(), Qt::PlainText);

        QSignalSpy finished{&workspaceWidget, &WorkflowWorkspaceWidget::finished};
        workspaceWidget.start();
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 5000);
        QLabel* bannerLabel{workspaceWidget.findChild<QLabel*>("banner")};
        QVERIFY(bannerLabel && bannerLabel->isVisible());
        QVERIFY(bannerLabel->text().contains(issue));
        QCOMPARE(bannerLabel->textFormat(), Qt::PlainText);
    }

    void sharedDisplayText()
    {
        const Object step{node("scale", "number.scale", "multiply-native")};
        QCOMPARE(stepTitle(numberStep("number.scale", "Scale number", {}, {}), step), QString("Scale number"));
        // An unavailable step type uses its saved ID.
        QCOMPARE(stepTitle({}, step), QString("number.scale"));
        Object instance{node("tool", "smartflow.component", "twice")};
        instance["component"] = Object{{"id", "twice"}};
        QCOMPARE(stepTitle({}, instance), QString("Component"));
        instance["component"] = Object{{"id", "twice"}, {"title", "Scale twice"}};
        QCOMPARE(stepTitle({}, instance), QString("Scale twice"));

        Object image{{"format", "png"}, {"width", 640}, {"height", 480}, {"data", "iVBORw0KGgoAAAA"}};
        QCOMPARE(valueText(image), QString("PNG image · 640 × 480 pixels"));
        QVERIFY(jsonText(image).contains("iVBORw0KGgoAAAA"));
        image["width"] = 0;
        QCOMPARE(valueText(image), jsonText(image));
        QCOMPARE(valueText(QJsonValue(QJsonValue::Undefined)), QString());
        QCOMPARE(valueText(QJsonValue()), QString("null"));
        QCOMPARE(valueText(1.5), QString("1.5"));
        QCOMPARE(valueText("text"), QString("\"text\""));
        QCOMPARE(valueText(Array{1, "two"}), QString("[1,\"two\"]"));

        QCOMPARE(stepCount(0, 1), QString("0/1 step"));
        QCOMPARE(stepCount(3, 5), QString("3/5 steps"));

        QCOMPARE(issueSummary({}), QString());
        QCOMPARE(issueSummary({"a", "b", "c"}), QString("a\nb\nc"));
        QCOMPARE(issueSummary({"a", "b", "c", "d"}), QString("a\nb\nc\n…and 1 more issue"));
        QCOMPARE(issueSummary({"a", "b\nb", "c", "d", "e"}), QString("a\nb\nb\nc\n…and 2 more issues"));
    }

    void textsWrapInNarrowPanels_data()
    {
        QTest::addColumn<double>("column"); // the share of the left panels
        QTest::addColumn<QString>("selection");
        QTest::addColumn<bool>("useMode");
        QTest::addColumn<QString>("problem"); // what to do wrong
        QTest::addColumn<QString>("text");
        QTest::newRow("Gantt without a run") << 27. << "a" << false << ""
                                             << "Run the pipeline to measure queue and execution time.";
        QTest::newRow("inspector without a node") << 73. << "" << false << ""
                                                  << "Select a node to inspect it.";
        QTest::newRow("refused value") << 73. << "a" << false << "value" << refused();
        QTest::newRow("long title") << 73. << "node_with_a_long_name" << false << "value"
                                    << "Left camera image – Each pixel";
        QTest::newRow("long input name") << 73. << "node_with_a_long_name" << false << "value"
                                         << "Input · left-camera-image";
        QTest::newRow("long parameter name") << 73. << "node_with_a_long_name" << false << "value"
                                             << "Largest difference";
        QTest::newRow("refused value beside long names")
            << 73. << "node_with_a_long_name" << false << "value" << refused();
        QTest::newRow("refused value in Use mode") << 73. << "tool" << true << "value" << refused();
        QTest::newRow("failed step in Use mode") << 73. << "tool" << true << "run"
                                                 << "The camera did not answer in time.";
        QTest::newRow("graph issues in Use mode") << 73. << "tool" << true << "graph"
                                                  << "This graph cannot run yet.";
    }

    void textsWrapInNarrowPanels()
    {
        QFETCH(double, column);
        QFETCH(QString, selection);
        QFETCH(bool, useMode);
        QFETCH(QString, problem);
        QFETCH(QString, text);
        const QFont usual{QApplication::font()};
        const auto restoreFont{qScopeGuard([&] { QApplication::setFont(usual); })};
        QFont larger{usual};
        larger.setPointSizeF(2 * usual.pointSizeF());
        QApplication::setFont(larger);
        WorkflowWorkspaceWidgetOptions o{opts()};
        const auto fail{[](const Invocation&) -> QJsonValue
                        {
                            throw std::runtime_error("The camera did not answer in time. Check its cable and its power "
                                                     "supply, then start the camera again and run the pipeline once "
                                                     "more. The settings of this step are kept until then.");
                        }};
        Step level{numberStep("test.level", "A", {}, {{"only", "B", {{"level", {}, Number{1, 0, 9}}}, fail}})};
        level.outputs = {{"n", "n@1"}};
        o.registry.add(level);
        const Object step{node("a", "test.level", "only")};
        const Object component{{"componentVersion", 1},
                               {"id", "c"},
                               {"version", 1},
                               {"title", "C"},
                               {"graph", graphOf("body", {step}, {})},
                               {"inputs", Array{}},
                               {"outputs", Array{Object{{"id", "n"}, {"node", "a"}, {"port", "n"}}}},
                               {"controls", Array{Object{{"id", "level"}, {"node", "a"}, {"param", "level"}}}}};
        Array nodes{instanceNode(component, "tool"), step};
        if (selection == "node_with_a_long_name")
        {
            Step wide{level};
            wide.id = "test.wide";
            wide.title = "Left camera image";
            wide.inputs = {{"left-camera-image", "n@1"}};
            wide.methods.first().title = "Each pixel";
            wide.methods.first().parameters.first().label = "Largest difference";
            wide.outputs = {{"result_with_a_long_name", "n@1"}, {"second", "n@1"}};
            o.registry.add(wide);
            nodes.append(node(selection, "test.wide", "only"));
        }
        if (problem == "graph")
            for (const QString& id : {"b", "c", "d"})
                nodes.append(node(id, "test.not-installed", "only"));
        o.initialWorkflowData = Object{{"workspaceVersion", 1},
                                       {"graph", graphOf("narrow", nodes, {})},
                                       {"selection", selection.isEmpty() ? QJsonValue{} : QJsonValue{selection}},
                                       {"column", column},
                                       {"row", 30}};
        WorkflowWorkspaceWidget e{o};
        e.resize(e.minimumSizeHint().width() + 150, 940); // narrow, but wide enough for the texts of one line
        e.show();
        e.setUseMode(useMode);
        QCoreApplication::processEvents();
        QLineEdit* editor{e.findChild<QLineEdit*>(useMode ? "use-level" : "param-level")};
        if (problem == "value")
        {
            QVERIFY(editor);
            editor->selectAll();
            QTest::keyClicks(editor, "10");
            QTest::keyClick(editor, Qt::Key_Return);
        }
        else if (problem == "run")
        {
            QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
            e.start();
            QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        }
        QCoreApplication::processEvents();
        const QWidget* panel{useMode ? e.findChild<QWidget*>("usePanel") : &e};
        const QLabel* label{nullptr};
        for (const QLabel* candidate : panel->findChildren<QLabel*>())
            if (candidate->isVisible() && candidate->text().contains(text))
                label = candidate;
        QVERIFY(label);
        const int flags{int(label->alignment()) | (label->wordWrap() ? int(Qt::TextWordWrap) : 0)};
        const QRect needed{label->fontMetrics().boundingRect(label->contentsRect(), flags, label->text())};
        // A panel can scroll down to the end of a text, but it has to show the whole width.
        const int width{label->visibleRegion().boundingRect().width()};
        QVERIFY2(width >= needed.width() && label->height() >= needed.height(),
                 qPrintable(QString("%1x%2 of %3x%4 pixels")
                                .arg(width)
                                .arg(label->height())
                                .arg(needed.width())
                                .arg(needed.height())));
        // The names around a refused value leave the field and its message in view.
        if (problem == "value")
        {
            QCOMPARE(editor->visibleRegion().boundingRect().width(), editor->width());
            const QScrollArea* inspector{e.findChild<QScrollArea*>()};
            QVERIFY(useMode || inspector->horizontalScrollBar()->maximum() == 0);
            // A name that is one long word goes on in the next line.
            for (const QLabel* name : inspector->findChildren<QLabel*>())
                if (name->text() == selection)
                {
                    const int lines{qCeil(double(name->fontMetrics().horizontalAdvance(selection)) / name->width())};
                    QVERIFY(name->height() >= lines * name->fontMetrics().height());
                }
        }
    }

    void longResultStaysInsideTheInspector()
    {
        // A list is one long word. It must not push the message of a refused value out of view.
        Array list;
        for (int i{0}; i < 100; ++i)
            list << i;
        WorkflowWorkspaceWidgetOptions o{opts()};
        const auto give{[list](const Invocation&) -> QJsonValue { return list; }};
        Step step{numberStep("test.list", "List", {}, {{"only", {}, {{"level", {}, Number{1, 0, 9}}}, give}})};
        step.outputs = {{"numbers", "list@1"}};
        o.registry.add(step);
        o.initialWorkflowData = Object{{"workspaceVersion", 1},
                                       {"graph", graphOf("list", {node("list", "test.list", "only")}, {})},
                                       {"selection", "list"}};
        WorkflowWorkspaceWidget e{o};
        show(e);
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QCoreApplication::processEvents();
        const QScrollArea* inspector{e.findChild<QScrollArea*>()};
        const QLabel* report{inspector->findChild<QLabel*>("inspectorReport")};
        QVERIFY(report && report->text().endsWith("98,99]"));
        QCOMPARE(inspector->horizontalScrollBar()->maximum(), 0);
        QVERIFY(report->width() <= inspector->viewport()->width());
        const int lines{qCeil(double(report->fontMetrics().horizontalAdvance(report->text())) / report->width())};
        QVERIFY(report->height() >= lines * report->fontMetrics().height());
    }

    void inspectorFieldEndsWithWorkspaceWidget()
    {
        // Typed text that was not entered is dropped with the workspace widget: hiding the window ends the edit,
        // and by then the workspace widget's state is gone.
        QString file{profile()};
        int changes{0};
        QObject receiver;
        {
            auto e{new WorkflowWorkspaceWidget(opts(file))};
            show(*e);
            connect(e, &WorkflowWorkspaceWidget::workspaceChanged, &receiver, [&] { ++changes; });
            connect(e, &WorkflowWorkspaceWidget::projectChanged, &receiver, [&] { ++changes; });
            connect(e, &WorkflowWorkspaceWidget::diagnostic, &receiver, [&] { ++changes; });
            QLineEdit* field{e->findChild<QScrollArea*>()->widget()->findChild<QLineEdit*>("param-factor")};
            QVERIFY(field);
            field->setFocus();
            field->selectAll();
            QTest::keyClicks(field, "9");
            QVERIFY(field->hasFocus() && field->isModified());
            delete e;
            QCoreApplication::processEvents();
            QCOMPARE(changes, 0);
            QVERIFY(!QFile::exists(file));
        }
        // The same field in an inspector that is rebuilt under it: the text belongs to the step that
        // was shown, so it is dropped and the loaded workspace stays intact.
        {
            WorkflowWorkspaceWidget e{opts()};
            show(e);
            QLineEdit* field{e.findChild<QScrollArea*>()->widget()->findChild<QLineEdit*>("param-factor")};
            QVERIFY(field);
            QPointer<QLineEdit> watched(field);
            field->setFocus();
            field->selectAll();
            QTest::keyClicks(field, "9");
            Object next{sourceGraph("number-scale", 4)};
            QVERIFY(e.loadDocument(next));
            QCOMPARE(e.activeGraph(), next);
            QTest::qWait(1);
            QVERIFY(!watched);
            e.undo();
            QCOMPARE(findNode(e.activeGraph(), "scale")["params"].toObject()["factor"].toInt(), 3);
        }
    }
};

static const TestArea<InspectorTests> area{"inspector"};
#include "inspector.moc"
