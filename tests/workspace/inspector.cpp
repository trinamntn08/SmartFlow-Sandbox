#include "support.h"
#include "../../src/workspace/ui/displayText.h"
#include "../../src/workspace/ui/parameterForm.h"
#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <smartflow/validation.h>
#include <QtWidgets>
#include <memory>
#include <stdexcept>

using namespace smartflow;

/// @brief The selected step's algorithm, parameters and inputs.
class InspectorTests final : public WorkspaceTest
{
    Q_OBJECT

  private slots:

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
        QComboBox* algorithm{combo("Algorithm")};
        QVERIFY(algorithm);
        algorithm->setCurrentIndex(1);
        emit algorithm->activated(1);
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
        QTest::newRow("algorithm-only") << 4;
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
        auto algorithm{scale["algorithm"].toObject()};
        if (extensions & 4)
            algorithm["definition-extension"] = "algorithm note";
        scale["algorithm"] = algorithm;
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
        QComboBox* algorithmBox{combo("Algorithm")};
        QComboBox* input{combo("number input")};
        QVERIFY(algorithmBox && input);
        QCOMPARE(algorithmBox->currentData().toJsonObject(), ref("multiply-python"));
        QCOMPARE(input->currentData().toJsonObject(), endpoint("source", "number"));
        QSignalSpy changes{&workspaceWidget, &WorkflowWorkspaceWidget::workspaceChanged};
        emit algorithmBox->activated(algorithmBox->currentIndex());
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
        Object stepType{stepTypeReference};
        stepType["title"] = "Wide source";
        stepType["output"] = Object{{"port", "number"}, {"schema", "number@1"}};
        Object first{firstReference};
        first["title"] = "Wide first";
        Object second{secondReference};
        second["title"] = "Wide second";

        WorkflowWorkspaceWidgetOptions o{opts()};
        o.initialWorkflowData = graphOf("numbers", {node("source", "number.source", "constant")}, {});
        o.registry.add(
            {stepType, {{first, [](const Invocation&) { return 7; }}, {second, [](const Invocation&) { return 13; }}}});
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
        QComboBox* algorithm{combo(e, "Algorithm")};
        QVERIFY(algorithm);
        QCOMPARE(algorithm->currentText(), "Wide first");
        algorithm->setFocus();
        QTest::keyClick(algorithm, Qt::Key_Down);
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
        const Object number{{"default", 3}, {"min", 1}, {"max", 10}};
        QCOMPARE(parseParameter(number, "2.5").value, QJsonValue(2.5));
        QCOMPARE(parseParameter(number, "2.5").issue, QString());
        for (const QString& text : {"", "three", "1,5", "nan", "inf"})
            QCOMPARE(parseParameter(number, text).issue, QString("Enter a number."));
        for (const QString& text : {"0", "10.01"})
            QCOMPARE(parseParameter(number, text).issue, QString("Value is outside the allowed range."));

        const Object text{{"default", "name"}};
        QCOMPARE(parseParameter(text, "42").value, QJsonValue("42"));
        QCOMPARE(parseParameter(text, "").value, QJsonValue(""));
        QCOMPARE(parseParameter(text, "").issue, QString());

        const Object list{{"default", Array{1, 2}}};
        QCOMPARE(parseParameter(list, "[3, 4]").value, QJsonValue(Array{3, 4}));
        QCOMPARE(parseParameter(list, "{\"a\": null}").value, QJsonValue(Object{{"a", QJsonValue()}}));
        for (const QString& input : {"", "[3", "1, 2", "word"})
            QCOMPARE(parseParameter(list, input).issue, QString("Enter a JSON value."));
    }

    void parameterFormAgreesWithValidation()
    {
        // The form and validate() each apply the declared range. A number one of them accepts and the other
        // refuses would be saved and then stop the graph, or be impossible to enter.
        const QList<Object> declarations{
            {{"default", 3}},
            {{"default", 3}, {"min", 1}},
            {{"default", 3}, {"max", 10}},
            {{"default", 3}, {"min", 1}, {"max", 10}},
            {{"default", 0.5}, {"min", -0.25}, {"max", 0.75}},
        };
        const QStringList numbers{"-1e300", "-1",   "-0.2500001", "-0.25", "0",         "0.75",
                                  "0.7501", "0.99", "1",          "10",    "10.000001", "1e300"};
        for (const Object& declaration : declarations)
        {
            Registry registry;
            Object step{ref("test.range")};
            step["output"] = Object{{"port", "value"}, {"schema", "number@1"}};
            Object algorithm{ref("only")};
            algorithm["parameters"] = Object{{"amount", declaration}};
            registry.add({step, {{algorithm, [](const Invocation&) { return QJsonValue(0); }}}});
            for (const QString& number : numbers)
            {
                const Object graph{
                    graphOf("range", {node("step", "test.range", "only", {{"amount", number.toDouble()}})}, {})};
                QVERIFY2(parseParameter(declaration, number).issue.isEmpty() == validate(graph, registry).isEmpty(),
                         qPrintable(number + " with " + jsonText(declaration)));
            }
        }
    }

    void parameterFormReportsAcceptedValues()
    {
        const Object algorithm{
            {"parameters", Object{{"count", Object{{"default", 3}, {"max", 10}, {"label", "Amount"}}},
                                  {"on", Object{{"default", false}}},
                                  {"size", Object{{"default", 1}, {"label", "Amount"}}}}}};
        QWidget panel;
        QVBoxLayout layout{&panel};
        QList<Object> commits;
        auto form{std::make_unique<ParameterForm>(
            layout, algorithm, Object{{"count", 4}}, "test-", ParameterForm::Undo::FieldOnly,
            [&](QString name, QJsonValue value, bool keepFocus) {
                commits << Object{{"name", name}, {"value", value}, {"keepFocus", keepFocus}};
            })};
        panel.show();
        QVERIFY(QTest::qWaitForWindowActive(&panel));
        const QList<QWidget*> editors{form->editors()};
        QCOMPARE(editors.size(), 3);
        auto count{qobject_cast<QLineEdit*>(editors[0])};
        auto on{qobject_cast<QCheckBox*>(editors[1])};
        auto size{qobject_cast<QLineEdit*>(editors[2])};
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
        // A refused draft survives a new saved value, and the other fields follow it.
        form->show({{"count", 6}, {"on", true}, {"size", 8}});
        QCOMPARE(count->text(), "11");
        QVERIFY(on->isChecked());
        QCOMPARE(size->text(), "8");
        QVERIFY(commits.isEmpty());
        count->selectAll();
        QTest::keyClicks(count, "7");
        QTest::keyClick(count, Qt::Key_Return);
        QCOMPARE(commits, (QList<Object>{{{"name", "count"}, {"value", 7}, {"keepFocus", true}}}));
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
        Object step{ref("test.plain-text")};
        step["output"] = Object{{"port", "value"}, {"schema", "number@1"}};
        Object implementation{ref("only")};
        implementation["parameters"] = Object{{"factor", Object{{"default", 3}, {"label", label}}}};
        options.registry.add({step, {{implementation, [issue](const Invocation&) -> QJsonValue {
                                          throw std::runtime_error(issue.toStdString());
                                      }}}});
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
        QCOMPARE(stepTitle({{"title", "Scale number"}}, step), QString("Scale number"));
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
