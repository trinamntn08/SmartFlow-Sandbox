#include <smartflow/component.h>
#include <smartflow/workspaceData.h>
#include <smartflow/workflowWorkspaceWidget.h>
#include <smartflow/graphData.h>
#include <smartflow/validation.h>
#include <smartflow/project.h>
#include <smartflow/pythonOperation.h>
#include "desktopOptions.h"
#include "imageDemo.h"
#include "imagePreviewWidget.h"
#include "imageViewerWidget.h"
#include <QLockFile>
#include <QSignalBlocker>
#include <QtTest>
#include <QtWidgets>
#include <chrono>
#include <memory>
#include <thread>
using namespace smartflow;

class WorkspaceTests : public QObject
{
    Q_OBJECT
    QTemporaryDir tmp;

    QString profile() const
    {
        return tmp.filePath(QUuid::createUuid().toString() + ".json");
    }

    WorkflowWorkspaceWidgetOptions opts(QString path = {})
    {
        WorkflowWorkspaceWidgetOptions o;
        o.autosaveFile = path;
        o.initialWorkflowData = readFile(QString(FIXTURES) + "/../../examples/number.workspace.json");
        auto def{[](QString id, QString title, Object inputs)
                 {
                     Object s{ref(id)};
                     s["title"] = title;
                     s["inputs"] = inputs;
                     s["output"] = Object{{"port", "number"}, {"schema", "number@1"}};
                     return s;
                 }};
        Object src{ref("constant")};
        src["title"] = "Constant value";
        src["parameters"] = Object{{"value", Object{{"default", 7}}}};
        o.registry.add({def("number.source", "Number source", {}),
                        {{src, [](const Invocation& c) { return c.params.value("value"); }}}});
        Object py{ref("multiply-python")};
        py["title"] = "Python";
        py["parameters"] = Object{{"factor", Object{{"default", 3}, {"label", "Factor"}}}};
        py["execution"] = Object{{"reentrant", true}};
        Object cpp{py};
        cpp["id"] = "multiply-native";
        cpp["title"] = "Native";
        QString root{QString(FIXTURES) + "/../.."};
        o.registry.add({def("number.scale", "Scale number", {{"number", "number@1"}}),
                        {{py, pythonOperation(PYTHON, root + "/python/smartflow/worker.py",
                                              root + "/tests/slow_step.py", "scale")},
                         {cpp, [](const Invocation& c)
                          { return c.inputs.value("number").toDouble() * c.params.value("factor").toDouble(); }}}});
        return o;
    }

    void show(WorkflowWorkspaceWidget& e)
    {
        e.resize(1440, 940);
        e.show();
        QCoreApplication::processEvents();
    }

    static QWidget* canvas(WorkflowWorkspaceWidget& e)
    {
        return e.findChild<QWidget*>("canvas");
    }

    static QString banner(WorkflowWorkspaceWidget& e)
    {
        return e.findChild<QLabel*>("banner")->text();
    }

    static QPushButton* button(WorkflowWorkspaceWidget& e, QString text)
    {
        for (QPushButton* b : e.findChildren<QPushButton*>())
            if (b->text() == text)
                return b;
        return nullptr;
    }

    static Object sourceGraph(QString id, int value)
    {
        Object node{{"id", "source"},
                    {"stepType", ref("number.source")},
                    {"algorithm", ref("constant")},
                    {"params", Object{{"value", value}}}};
        return {{"schemaVersion", 2}, {"id", id}, {"nodes", Array{node}}, {"edges", Array{}}};
    }

    // The given graph, then a native one-node graph with the ID "second". Each has its last node selected.
    static Object twoGraphs(Object first)
    {
        Object views{{first["id"].toString(), Object{{"selection", first["nodes"].toArray().last().toObject()["id"]}}},
                     {"second", Object{{"selection", "source"}}}};
        return {{"projectVersion", 1},
                {"id", "pair"},
                {"graphs", Array{first, sourceGraph("second", 5)}},
                {"components", Array{}},
                {"workspace", Object{{"graphs", views}}}};
    }

    static void drag(QWidget* c, QPoint a, QPoint b, bool cancel = false)
    {
        QTest::mousePress(c, Qt::LeftButton, {}, a);
        QTest::mouseMove(c, b);
        if (cancel)
            QTest::keyClick(c, Qt::Key_Escape);
        QTest::mouseRelease(c, Qt::LeftButton, {}, b);
    }

    std::atomic_int active{0};
    std::atomic_int peak{0};
    std::atomic_int calls{0};
    std::atomic_int tallies{0};
    std::atomic_bool held{false};

    // opts() plus a step that fails, a step with two outputs, a source that counts its calls, a consumer
    // that waits while `held` is set, and a step that keeps its thread while `held` is set without
    // checking for cancellation, counting its calls and how many of them overlap.
    WorkflowWorkspaceWidgetOptions lab()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        auto step{[](QString id, QString title, Object inputs)
                  {
                      Object s{ref(id)};
                      s["title"] = title;
                      s["inputs"] = inputs;
                      s["output"] = Object{{"port", "number"}, {"schema", "number@1"}};
                      return s;
                  }};
        auto only{[](QString title, Object fields = {})
                  {
                      Object a{ref("only")};
                      a["title"] = title;
                      a["parameters"] = fields;
                      a["execution"] = Object{{"reentrant", true}};
                      return a;
                  }};
        o.registry.add({step("lab.flaky", "Failing number", {}), {{only("Throw"), [](const Invocation&) -> QJsonValue {
                                                                       throw std::runtime_error(
                                                                           "deliberate native failure");
                                                                   }}}});
        Object split{step("lab.split", "Split number", {{"number", "number@1"}})};
        split.remove("output");
        split["outputs"] = Object{{"low", "number@1"}, {"high", "number@1"}};
        o.registry.add({split,
                        {{only("Around"),
                          [](const Invocation& c) -> QJsonValue
                          {
                              double x{c.inputs.value("number").toDouble()};
                              return Object{{"low", x - 1}, {"high", x + 1}};
                          }}}});
        o.registry.add({step("lab.hold", "Held number", {}),
                        {{only("Hold", {{"value", Object{{"default", 1}}}}),
                          [this](const Invocation& c) -> QJsonValue
                          {
                              int now{++active};
                              int seen{peak.load()};
                              while (now > seen && !peak.compare_exchange_weak(seen, now))
                              {
                              }
                              ++calls;
                              QElapsedTimer waited;
                              waited.start();
                              while (held && waited.elapsed() < 10000)
                                  QThread::msleep(2);
                              --active;
                              return c.params.value("value");
                          }}}});
        o.registry.add({step("lab.tally", "Counted number", {}),
                        {{only("Count", {{"value", Object{{"default", 1}}}}),
                          [this](const Invocation& c) -> QJsonValue
                          {
                              ++tallies;
                              return c.params.value("value");
                          }}}});
        o.registry.add({step("lab.slow", "Slow scale", {{"number", "number@1"}}),
                        {{only("Wait", {{"factor", Object{{"default", 3}}}}),
                          [this](const Invocation& c) -> QJsonValue
                          {
                              QElapsedTimer waited;
                              waited.start();
                              while (held && !c.cancelled() && waited.elapsed() < 10000)
                                  QThread::msleep(2);
                              return c.inputs.value("number").toDouble() * c.params.value("factor").toDouble();
                          }}}});
        return o;
    }

    static Object node(QString id, QString stepType, QString algorithm, Object params = {})
    {
        return {{"id", id}, {"stepType", ref(stepType)}, {"algorithm", ref(algorithm)}, {"params", params}};
    }

    static Object wire(QString from, QString output, QString to)
    {
        return {{"from", endpoint(from, output)}, {"to", endpoint(to, "number")}};
    }

    static Object graphOf(QString id, Array nodes, Array edges)
    {
        return {{"schemaVersion", 2}, {"id", id}, {"nodes", nodes}, {"edges", edges}};
    }

    static Object report(const Object& run, QString id)
    {
        return run.value("nodes").toObject().value(id).toObject();
    }

    static QJsonValue output(WorkflowWorkspaceWidget& e, QString id)
    {
        return e.lastRun().value("outputs").toObject().value(id);
    }

    // Waits, with the event loop running, until the displayed run reports this status for the step.
    static bool reaches(WorkflowWorkspaceWidget& e, QString id, QString status, int timeout = 5000)
    {
        QElapsedTimer waited;
        waited.start();
        while (report(e.lastRun(), id).value("status").toString() != status)
        {
            if (waited.elapsed() > timeout)
                return false;
            QTest::qWait(5);
        }
        return true;
    }

    // Commits a parameter of the selected step through its inspector field.
    static void setParam(WorkflowWorkspaceWidget& e, QString name, QString text)
    {
        QLineEdit* field{e.findChild<QScrollArea*>()->widget()->findChild<QLineEdit*>("param-" + name)};
        QVERIFY(field);
        field->setFocus();
        field->selectAll();
        QTest::keyClicks(field, text);
        QTest::keyClick(field, Qt::Key_Return);
    }

    static QStringList items(QComboBox* box)
    {
        QStringList texts;
        for (int i{0}; i < box->count(); ++i)
            texts << box->itemText(i);
        return texts;
    }

    static QComboBox* combo(WorkflowWorkspaceWidget& e, QString label)
    {
        for (QComboBox* box : e.findChildren<QComboBox*>())
            if (box->isVisible() && box->accessibleName() == label)
                return box;
        return nullptr;
    }

    static bool shows(WorkflowWorkspaceWidget& e, QString text)
    {
        for (QLabel* l : e.findChildren<QLabel*>())
            if (l->isVisible() && l->text().contains(text))
                return true;
        return false;
    }

    // Whether a pixel within two pixels of the point passes the test.
    static bool painted(QWidget* c, QPoint at, std::function<bool(QColor)> test)
    {
        auto image{c->grab().toImage()};
        qreal ratio{image.devicePixelRatio()};
        auto center{QPoint(qRound(at.x() * ratio), qRound(at.y() * ratio))};
        for (int y{-2}; y <= 2; ++y)
            for (int x{-2}; x <= 2; ++x)
                if (test(image.pixelColor(center + QPoint(x, y))))
                    return true;
        return false;
    }

    static void setDarkCanvasPalette(QWidget* canvas)
    {
        QPalette palette{canvas->palette()};
        palette.setColor(QPalette::Window, Qt::black);
        palette.setColor(QPalette::WindowText, Qt::cyan);
        palette.setColor(QPalette::Base, Qt::black);
        palette.setColor(QPalette::Highlight, Qt::cyan);
        canvas->setPalette(palette);
    }

    static bool wirePainted(QWidget* canvas, QPoint at)
    {
        return painted(canvas, at,
                       [](QColor color)
                       { return color.green() - color.red() > 110 && color.blue() - color.red() > 110; });
    }

    static void wheel(QWidget* c, QPoint pt)
    {
        QWheelEvent event{pt, c->mapToGlobal(pt), QPoint(), QPoint(0, -120), Qt::NoButton,
                          {}, Qt::NoScrollPhase,  false};
        QApplication::sendEvent(c, &event);
    }

    // Component and graph helpers.
    static QString example(QString name)
    {
        return QDir::cleanPath(QString(FIXTURES) + "/../../examples/" + name);
    }

    // source 7 -> a (x3) -> b (x2) -> sink (x1), all native: 42.
    static Object chain()
    {
        return graphOf("chain",
                       {node("source", "number.source", "constant", {{"value", 7}}),
                        node("a", "number.scale", "multiply-native", {{"factor", 3}}),
                        node("b", "number.scale", "multiply-native", {{"factor", 2}}),
                        node("sink", "number.scale", "multiply-native", {{"factor", 1}})},
                       {wire("source", "number", "a"), wire("a", "number", "b"), wire("b", "number", "sink")});
    }

    static QStringList nodeIds(const Object& graph)
    {
        QStringList ids;
        for (const QJsonValue& v : graph["nodes"].toArray())
            ids << v.toObject()["id"].toString();
        return ids;
    }

    static QStringList library(WorkflowWorkspaceWidget& e)
    {
        QStringList ids;
        for (const QJsonValue& v : e.project()["components"].toArray())
            ids << QString("%1@%2").arg(v.toObject()["id"].toString()).arg(v.toObject()["version"].toInteger());
        return ids;
    }

    static QLineEdit* useField(WorkflowWorkspaceWidget& e, QString name)
    {
        QWidget* controls{e.findChild<QWidget*>("useControls")};
        QWidget* fields{controls->findChild<QWidget*>("useFields", Qt::FindDirectChildrenOnly)};
        return fields ? fields->findChild<QLineEdit*>("use-" + name) : nullptr;
    }

    static QAction* entry(QMenu* menu, QString text)
    {
        if (menu)
            for (QAction* a : menu->actions())
                if (a->text() == text)
                    return a;
        return nullptr;
    }

    static void chooseViewerPort(WorkflowWorkspaceWidget& workspaceWidget, QPoint position, QString group, QString port,
                                 bool checked = false)
    {
        QWidget* targetCanvas{canvas(workspaceWidget)};
        QVERIFY(targetCanvas && targetCanvas->isVisible());
        bool activated{false};
        QTimer::singleShot(
            0, targetCanvas,
            [&]
            {
                auto* menu{qobject_cast<QMenu*>(QApplication::activePopupWidget())};
                QVERIFY(menu);
                const auto dismiss{qScopeGuard([&] { menu->close(); })};
                const auto actions{menu->actions()};
                QCOMPARE(actions.size(), 3);
                QCOMPARE(actions[0]->text(), "View port");
                QVERIFY(actions[1]->isSeparator());
                QCOMPARE(actions[2]->text(), "Remove node");
                QAction* viewPort{entry(menu, "View port")};
                QVERIFY(viewPort && viewPort->menu());
                QAction* direction{entry(viewPort->menu(), group)};
                QVERIFY(direction && direction->menu());
                QAction* choice{entry(direction->menu(), port)};
                QVERIFY(choice && choice->isEnabled());
                QCOMPARE(choice->isChecked(), checked);
                menu->setActiveAction(viewPort);
                QTest::keyClick(menu, Qt::Key_Right);
                viewPort->menu()->setActiveAction(direction);
                QTest::keyClick(viewPort->menu(), Qt::Key_Right);
                direction->menu()->setActiveAction(choice);
                QTest::keyClick(direction->menu(), Qt::Key_Return);
                activated = true;
            });
        QContextMenuEvent event{QContextMenuEvent::Mouse, position, targetCanvas->mapToGlobal(position)};
        QApplication::sendEvent(targetCanvas, &event);
        QVERIFY(activated);
    }

    static QAction* componentAction(WorkflowWorkspaceWidget& e, QString text)
    {
        return entry(e.findChild<QMenu*>("componentsMenu"), text);
    }

    static QStringList listedGraphs(WorkflowWorkspaceWidget& e)
    {
        QStringList ids;
        for (QAction* action : e.findChild<QMenu*>("graphChoices")->actions())
            ids << action->data().toString();
        return ids;
    }

    static QString checkedGraph(WorkflowWorkspaceWidget& e)
    {
        for (QAction* action : e.findChild<QMenu*>("graphChoices")->actions())
            if (action->isChecked())
                return action->data().toString();
        return {};
    }

    static void chooseGraph(WorkflowWorkspaceWidget& e, QString id)
    {
        QAction* action{entry(e.findChild<QMenu*>("graphChoices"), id)};
        QVERIFY(action && action->isCheckable());
        action->trigger();
    }

    static void openSettings(WorkflowWorkspaceWidget& e)
    {
        QPushButton* button{e.findChild<QPushButton*>("runSettingsButton")};
        QVERIFY(button && button->isVisible());
        if (!e.findChild<QWidget*>("runSettingsPanel")->isVisible())
            QTest::mouseClick(button, Qt::LeftButton);
        QCoreApplication::processEvents();
        QVERIFY(e.findChild<QWidget*>("runSettingsPanel")->isVisible());
    }

    static QAction* libraryAction(WorkflowWorkspaceWidget& e, QString menu, QString text)
    {
        return entry(e.findChild<QMenu*>(menu), text);
    }

    static QDialog* componentDialog(WorkflowWorkspaceWidget& e)
    {
        return e.findChild<QDialog*>("componentDialog");
    }

    static QStringList cells(QTableWidget* table, int row)
    {
        return {table->item(row, 1)->text(), table->item(row, 2)->text(), table->item(row, 3)->text()};
    }

    static QStringList checkedSteps(QListWidget* list)
    {
        QStringList ids;
        for (int i{0}; i < list->count(); ++i)
            if (list->item(i)->checkState() == Qt::Checked)
                ids << list->item(i)->data(Qt::UserRole).toString();
        return ids;
    }

    // Answers the modal dialog the next action opens.
    static void chooseFile(const QString& path)
    {
        QTimer::singleShot(80,
                           [path]
                           {
                               auto dialog{qobject_cast<QFileDialog*>(QApplication::activeModalWidget())};
                               if (!dialog)
                               {
                                   QFAIL("Expected file chooser");
                                   return;
                               }
                               QLineEdit* field{dialog->findChild<QLineEdit*>("fileNameEdit")};
                               QVERIFY(field);
                               dialog->setDirectory(QFileInfo(path).absolutePath());
                               field->setText(QFileInfo(path).fileName());
                               QTimer::singleShot(0, dialog, [dialog] { static_cast<QDialog*>(dialog)->accept(); });
                           });
    }

    static void answer(QMessageBox::StandardButton choice)
    {
        QTimer::singleShot(80,
                           [choice]
                           {
                               auto box{qobject_cast<QMessageBox*>(QApplication::activeModalWidget())};
                               if (!box)
                               {
                                   QFAIL("Expected a confirmation");
                                   return;
                               }
                               box->button(choice)->click();
                           });
    }

    static void enterText(QString text, bool accept = true)
    {
        QTimer::singleShot(80,
                           [text, accept]
                           {
                               auto dialog{qobject_cast<QInputDialog*>(QApplication::activeModalWidget())};
                               if (!dialog)
                               {
                                   QFAIL("Expected a text prompt");
                                   return;
                               }
                               dialog->setTextValue(text);
                               if (accept)
                                   dialog->accept();
                               else
                                   dialog->reject();
                           });
    }

  private slots:

    void initTestCase()
    {
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    }

    void fileAndWorkflowMenus()
    {
        WorkflowWorkspaceWidgetOptions o{opts(tmp.filePath("fresh/profile.json"))};
        WorkflowWorkspaceWidget e{o};
        show(e);
        auto action{[&](QString label) -> QAction*
                    {
                        for (QMenu* m : e.findChildren<QMenu*>())
                            for (QAction* a : m->actions())
                                if (a->text() == label)
                                    return a;
                        return nullptr;
                    }};
        auto choose{[](const QString& path, const QString& suggested = {})
                    {
                        QTimer::singleShot(
                            80,
                            [path, suggested]
                            {
                                auto dialog{qobject_cast<QFileDialog*>(QApplication::activeModalWidget())};
                                if (!dialog)
                                {
                                    QFAIL("Expected file chooser");
                                    return;
                                }
                                QLineEdit* field{dialog->findChild<QLineEdit*>("fileNameEdit")};
                                QVERIFY(field);
                                if (!suggested.isEmpty())
                                    QCOMPARE(field->text(), suggested);
                                dialog->setDirectory(QFileInfo(path).absolutePath());
                                field->setText(QFileInfo(path).fileName());
                                QTimer::singleShot(0, dialog, [dialog] { static_cast<QDialog*>(dialog)->accept(); });
                            });
                    }};
        Object original{e.activeGraph()};
        Object imported{original};
        auto nodes{imported["nodes"].toArray()};
        auto source{nodes[0].toObject()};
        source["params"] = Object{{"value", 11}};
        nodes[0] = source;
        imported["nodes"] = nodes;
        QString input{tmp.filePath("Eleven.json")};
        writeFile(input, imported);
        choose(input);
        QAction* import{action("Import graph JSON…")};
        QVERIFY(import);
        import->trigger();
        QCOMPARE(e.activeGraph(), imported);
        QVERIFY(action("Eleven"));
        e.undo();
        QCOMPARE(e.activeGraph(), original);
        e.redo();
        QCOMPARE(e.activeGraph(), imported);
        QString graphPath{tmp.filePath("exported.json")};
        choose(graphPath);
        action("Export graph JSON…")->trigger();
        QCOMPARE(readFile(graphPath), imported);
        QString ws{tmp.filePath("saved.workspace.json")};
        QVERIFY(!action("Save workspace…") && !action("Open workspace…"));
        QAction* exportWorkspace{action("Export workspace JSON…")};
        QAction* open{action("Open…")};
        QAction* saveProject{action("Save project…")};
        QVERIFY(exportWorkspace && open && saveProject && action("Export diagnostics…"));
        choose(ws, "number-scale.workspace.json");
        exportWorkspace->trigger();
        QCOMPARE(readFile(ws), e.workspace());
        e.undo();
        choose(ws);
        open->trigger();
        QCOMPARE(e.activeGraph(), imported);
        e.undo();
        QCOMPARE(e.activeGraph(), original);
        // A saved project reopens as it was and starts a new history.
        QString projectPath{tmp.filePath("saved.project.json")};
        choose(projectPath, "number-scale.project.json");
        saveProject->trigger();
        Object saved{e.project()};
        QCOMPARE(readFile(projectPath), saved);
        QCOMPARE(saved["projectVersion"].toInt(), 1);
        e.redo();
        QCOMPARE(e.activeGraph(), imported);
        choose(projectPath);
        open->trigger();
        QCOMPARE(e.project(), saved);
        QCOMPARE(e.activeGraph(), original);
        QVERIFY(!button(e, "Undo")->isEnabled() && !button(e, "Redo")->isEnabled());
        e.undo();
        QCOMPARE(e.project(), saved);
        // Open also accepts a bare graph, as one undoable edit of the active graph.
        choose(graphPath);
        open->trigger();
        QCOMPARE(e.activeGraph(), imported);
        e.undo();
        QCOMPARE(e.activeGraph(), original);
        // An unreadable choice leaves the project as it was.
        QString broken{tmp.filePath("broken.json")};
        writeFile(broken, Object{{"projectVersion", 1}, {"id", "broken"}, {"graphs", Array{}}});
        choose(broken);
        open->trigger();
        QCOMPARE(e.project(), saved);
        QVERIFY(banner(e).contains("1–64 graphs"));
        // Importing a graph whose ID another graph of the project uses changes nothing, the library included.
        QVERIFY(e.loadDocument(twoGraphs(original)));
        Object pair{e.project()};
        const QString libraryPath{o.autosaveFile + ".workflows.json"};
        const Object savedLibrary{readFile(libraryPath)};
        QString taken{tmp.filePath("Taken.json")};
        writeFile(taken, sourceGraph("second", 9));
        choose(taken);
        action("Import graph JSON…")->trigger();
        QCOMPARE(e.project(), pair);
        QVERIFY(banner(e).contains("already has a graph"));
        QVERIFY(!action("Taken"));
        QCOMPARE(readFile(libraryPath), savedLibrary);

        // A failed library write leaves the imported graph usable and reports the library problem.
        const QString temporary{tmp.filePath("Unlisted import.json")};
        const Object withoutSavedName{sourceGraph("number-scale", 17)};
        writeFile(temporary, withoutSavedName);
        {
            QFile library{libraryPath};
            QVERIFY(library.open(QIODevice::WriteOnly | QIODevice::Truncate));
            QCOMPARE(library.write("broken"), qint64{6});
        }
        choose(temporary);
        import->trigger();
        QCOMPARE(e.activeGraph(), withoutSavedName);
        QVERIFY(!action("Unlisted import"));
        QVERIFY(banner(e).contains("Could not update its library entry"));
        QCOMPARE(workspaceOf(readFile(o.autosaveFile))["graph"].toObject(), withoutSavedName);
        {
            QFile library{libraryPath};
            QVERIFY(library.open(QIODevice::ReadOnly));
            QCOMPARE(library.readAll(), QByteArray("broken"));
        }
        writeFile(libraryPath, savedLibrary);

        const QString retryName{"Retryable export"};
        const auto chooseExport{
            [&](const QString& path)
            {
                QTimer::singleShot(80,
                                   [&, path]
                                   {
                                       auto prompt{qobject_cast<QInputDialog*>(QApplication::activeModalWidget())};
                                       QVERIFY(prompt);
                                       prompt->setTextValue(retryName);
                                       choose(path, retryName + ".json");
                                       prompt->accept();
                                   });
            }};
        const QString partialFile{tmp.filePath("partial-export.json")};
        const QString retryFile{tmp.filePath("retried-export.json")};
        QAction* exportGraph{action("Export graph JSON…")};
        QVERIFY(exportGraph);
        QSignalSpy beforeRetryDiagnostics{&e, &WorkflowWorkspaceWidget::diagnostic};
        {
            QLockFile lock{libraryPath + ".lock"};
            QVERIFY(lock.tryLock(0));
            chooseExport(partialFile);
            exportGraph->trigger();
            QCOMPARE(readFile(partialFile), withoutSavedName);
            QCOMPARE(readFile(libraryPath), savedLibrary);
            QVERIFY(!action(retryName));
            QCOMPARE(beforeRetryDiagnostics.size(), 1);
            QVERIFY(banner(e).contains("Graph exported. Could not update its workflow library entry"));
            QVERIFY(banner(e).contains("busy"));
        }
        chooseExport(retryFile);
        exportGraph->trigger();
        QCOMPARE(readFile(retryFile), withoutSavedName);
        QVERIFY(action(retryName));
        Object expectedLibrary{savedLibrary};
        expectedLibrary[retryName] = withoutSavedName;
        QCOMPARE(readFile(libraryPath), expectedLibrary);
        QCOMPARE(beforeRetryDiagnostics.size(), 1);

        QVERIFY(e.loadDocument(saved));
        WorkflowWorkspaceWidget reopened{o};
        show(reopened);
        bool named{false};
        for (QMenu* m : reopened.findChildren<QMenu*>())
            for (QAction* a : m->actions())
                named |= a->text() == "Eleven";
        QVERIFY(named);

        QTest::keyClick(canvas(reopened), Qt::Key_Left);
        const Object newerRecovery{readFile(o.autosaveFile)};
        choose(input);
        action("Import graph JSON…")->trigger();
        QCOMPARE(e.activeGraph(), imported);
        QVERIFY(banner(e).contains("Another window saved a newer project"));
        QCOMPARE(readFile(o.autosaveFile), newerRecovery);
    }

    void memoryOnlyFiles()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString previous{QDir::currentPath()};
        const auto restoreDirectory{qScopeGuard([&] { QDir::setCurrent(previous); })};
        QVERIFY(QDir::setCurrent(directory.path()));

        WorkflowWorkspaceWidget e{opts()};
        show(e);
        QMenu* workflows{e.findChild<QMenu*>("workflowMenu")};
        QAction* import{entry(workflows, "Import graph JSON…")};
        QPushButton* file{e.findChild<QPushButton*>("fileButton")};
        QVERIFY(import && file);
        QAction* save{entry(file->menu(), "Save project…")};
        QVERIFY(save);

        Object graph{sourceGraph("memory-demo", 17)};
        graph["extension"] = Object{{"retained", true}};
        const QString graphPath{directory.filePath("Transient workflow.json")};
        writeFile(graphPath, graph);
        chooseFile(graphPath);
        import->trigger();
        QCOMPARE(e.activeGraph(), graph);
        QVERIFY(entry(workflows, "Transient workflow"));
        QVERIFY(banner(e).isEmpty());
        e.undo();
        e.redo();
        QCOMPARE(e.activeGraph(), graph);

        const QString projectPath{directory.filePath("Explicit project.json")};
        chooseFile(projectPath);
        save->trigger();
        QCOMPARE(readFile(projectPath), e.project());
        QVERIFY(!readFile(projectPath).contains("autosaveRevision"));
        const QStringList files{QDir(directory.path()).entryList(QDir::Files | QDir::Hidden)};
        QCOMPARE(files.size(), 2);
        QVERIFY(files.contains("Transient workflow.json") && files.contains("Explicit project.json"));

        WorkflowWorkspaceWidget fresh{opts()};
        QVERIFY(fresh.loadDocument(readFile(projectPath)));
        QCOMPARE(fresh.activeGraph(), graph);
        QVERIFY(!entry(fresh.findChild<QMenu*>("workflowMenu"), "Transient workflow"));
    }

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
        auto edges{e.activeGraph()["edges"].toArray()};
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

    void viewChangesKeepTimelineRows()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        auto graph{o.initialWorkflowData["graph"].toObject()};
        auto nodes{graph["nodes"].toArray()};
        auto scale{nodes[1].toObject()};
        scale["algorithm"] = ref("multiply-native");
        nodes[1] = scale;
        graph["nodes"] = nodes;
        o.initialWorkflowData["graph"] = graph;
        WorkflowWorkspaceWidget e{o};
        show(e);
        QTreeWidget* gantt{e.findChild<QTreeWidget*>("ganttRows")};
        QScrollArea* inspector{e.findChild<QScrollArea*>()};
        QLabel* viewer{e.findChild<QLabel*>("resultValue")};
        QVERIFY(gantt && inspector && viewer);
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QCOMPARE(viewer->text(), "21");
        QCOMPARE(gantt->topLevelItemCount(), 2);

        QSignalSpy resets{gantt->model(), &QAbstractItemModel::modelReset};
        QSignalSpy rows{gantt->model(), &QAbstractItemModel::rowsInserted};
        QSignalSpy selections{&e, &WorkflowWorkspaceWidget::selectionChanged};
        QWidget* c{canvas(e)};
        QTest::mouseClick(gantt->viewport(), Qt::LeftButton, {},
                          gantt->visualItemRect(gantt->topLevelItem(0)).center());
        QCOMPARE(e.workspace()["selection"].toString(), "source");
        QTest::mouseClick(c, Qt::LeftButton, {}, QPoint(228, 35));
        QVERIFY(gantt->currentItem());
        QCOMPARE(gantt->currentItem()->text(0), "scale");
        QString activated;
        connect(gantt, &QTreeWidget::itemActivated, &e, [&](QTreeWidgetItem* item) { activated = item->text(0); });
        gantt->setFocus();
        QTest::keyClick(gantt, Qt::Key_Return);
        QCOMPARE(activated, "scale");
        QCOMPARE(e.workspace()["selection"].toString(), "scale");

        QTest::mouseClick(c, Qt::LeftButton, {}, QPoint(45, 35));
        QCOMPARE(selections.size(), 3);
        QCOMPARE(gantt->selectedItems().size(), 1);
        QCOMPARE(gantt->selectedItems().first()->text(0), "source");
        QLabel* report{inspector->widget()->findChild<QLabel*>("inspectorReport")};
        QVERIFY(report);
        QVERIFY(report->text().endsWith("7"));

        QWidget* sourceInspector{inspector->widget()};
        wheel(c, {250, 140});
        QTest::keyClick(c, Qt::Key_Left);
        QComboBox* panel{combo(e, "Viewer display")};
        QVERIFY(panel);
        QCOMPARE(items(panel), (QStringList{"Pipeline graph", "Viewer", "Execution Gantt", "Step inspector"}));
        const int shown{panel->findData("inspector")};
        QVERIFY(shown >= 0);
        emit panel->activated(shown);
        QCOMPARE(e.workspace()["panels"].toArray()[1].toString(), "inspector");
        QCOMPARE(inspector->widget(), sourceInspector);
        QCOMPARE(viewer->text(), "7");
        QCOMPARE(resets.size(), 0);
        QCOMPARE(rows.size(), 0);

        setParam(e, "value", "8");
        QVERIFY(e.lastRun().isEmpty());
        QCOMPARE(gantt->topLevelItemCount(), 0);
        QVERIFY(button(e, "Undo")->isEnabled());
        e.undo();
        QCOMPARE(e.activeGraph(), graph);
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

    void blockedHostSignalsStillRefreshWorkspaceWidget()
    {
        WorkflowWorkspaceWidget workspaceWidget{opts()};
        QPushButton* run{workspaceWidget.findChild<QPushButton*>("run")};
        QVERIFY(run && run->isEnabled());
        QSignalSpy changes{&workspaceWidget, &WorkflowWorkspaceWidget::workspaceChanged};
        QSignalSpy diagnostics{&workspaceWidget, &WorkflowWorkspaceWidget::diagnostic};
        Object disconnected{workspaceWidget.activeGraph()};
        disconnected["edges"] = Array{};
        {
            const QSignalBlocker blocked{&workspaceWidget};
            QVERIFY(workspaceWidget.loadDocument(disconnected));
            QCOMPARE(banner(workspaceWidget), "scale: connect input number.");
            QVERIFY(!run->isEnabled());
            QCOMPARE(changes.size(), 0);
            QCOMPARE(diagnostics.size(), 0);
        }

        workspaceWidget.undo();
        QVERIFY(banner(workspaceWidget).isEmpty());
        QVERIFY(run->isEnabled());
        QCOMPARE(changes.size(), 1);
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
        drag(c, source, empty);     // An output drag has no incoming edge to remove.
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
            auto graphs{project["graphs"].toArray()};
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

    void restoreAndAutosave()
    {
        QString file{profile()};
        Object saved;
        {
            WorkflowWorkspaceWidget e{opts(file)};
            show(e);
            QWidget* c{canvas(e)};
            QSignalSpy changes{&e, &WorkflowWorkspaceWidget::workspaceChanged};
            QTest::mousePress(c, Qt::LeftButton, {}, QPoint(60, 175));
            QTest::mouseMove(c, {140, 215});
            wheel(c, {140, 215});
            QTest::keyClick(c, Qt::Key_Escape);
            QTest::mouseRelease(c, Qt::LeftButton, {}, QPoint(140, 215));
            drag(c, {60, 175}, {140, 215}, true);
            QCOMPARE(changes.size(), 0);
            drag(c, {60, 175}, {140, 215});
            QCOMPARE(changes.size(), 1);
            for (int i{0}; i < 3; i++)
                wheel(c, {250, 140});
            QCOMPARE(qRound(e.workspace()["viewport"].toObject()["scale"].toDouble() * 100), 53);
            for (QWidget* w : e.findChildren<QWidget*>())
            {
                if (w->accessibleName() == "Resize columns")
                    QTest::keyClick(w, Qt::Key_Right);
                if (w->accessibleName() == "Resize rows")
                    QTest::keyClick(w, Qt::Key_Up);
            }
            for (QComboBox* box : e.findChildren<QComboBox*>())
                if (box->accessibleName() == "Viewer display")
                {
                    int i{box->findData("inspector")};
                    box->setCurrentIndex(i);
                    emit box->activated(i);
                    break;
                }
            saved = e.workspace();
            QCOMPARE(saved["column"].toInt(), 59);
            QCOMPARE(saved["row"].toInt(), 60);
            QCOMPARE(saved["panels"].toArray()[1].toString(), "inspector");
        }
        WorkflowWorkspaceWidget first{opts(file)};
        show(first);
        QCOMPARE(first.workspace(), saved);
        WorkflowWorkspaceWidget newer{opts(file)};
        show(newer);
        QTest::keyClick(canvas(newer), Qt::Key_Left);
        Object latest{newer.workspace()};
        QTest::keyClick(canvas(first), Qt::Key_Right);
        QCOMPARE(workspaceOf(readProject(readFile(file), false)), latest);
        QVERIFY(banner(first).contains("Save project"));
        QFile corrupt{file};
        QVERIFY(corrupt.open(QIODevice::WriteOnly));
        corrupt.write("{");
        corrupt.close();
        WorkflowWorkspaceWidget recovered{opts(file)};
        show(recovered);
        QVERIFY(recovered.findChild<QLabel*>("banner")->text().contains("restore"));
        QTest::keyClick(canvas(recovered), Qt::Key_Left);
        QCOMPARE(workspaceOf(readProject(readFile(file), false)), recovered.workspace());
        QFile backup{file + ".unreadable"};
        QVERIFY(backup.open(QIODevice::ReadOnly));
        QCOMPARE(backup.readAll(), QByteArray("{"));
        backup.close();
        // A readable file this build rejects is kept beside the recovery file before an edit replaces it.
        Object future{{"projectVersion", 2}, {"autosaveRevision", "later"}};
        writeFile(file, future);
        WorkflowWorkspaceWidget rejected{opts(file)};
        show(rejected);
        QVERIFY(banner(rejected).contains("restore") && banner(rejected).contains(".unreadable"));
        QTest::keyClick(canvas(rejected), Qt::Key_Left);
        QCOMPARE(workspaceOf(readProject(readFile(file), false)), rejected.workspace());
        QCOMPARE(readFile(file + ".unreadable"), future);
    }

    void recoveryRejectsUnversionedChanges_data()
    {
        QTest::addColumn<QByteArray>("before");
        QTest::addColumn<QByteArray>("after");
        const QJsonDocument legacy{sourceGraph("legacy", 7)};
        const QByteArray versionless{legacy.toJson(QJsonDocument::Compact)};
        QTest::newRow("versionless-appeared") << QByteArray{} << versionless;
        QTest::newRow("malformed-appeared") << QByteArray{} << QByteArray("{");
        QTest::newRow("versionless-changed") << versionless << QByteArray(versionless + " ");
        QTest::newRow("malformed-changed") << QByteArray("{x") << QByteArray("{y");
        QTest::newRow("versionless-deleted") << versionless << QByteArray{};
        QTest::newRow("malformed-deleted") << QByteArray("{") << QByteArray{};
    }

    void recoveryRejectsUnversionedChanges()
    {
        QFETCH(QByteArray, before);
        QFETCH(QByteArray, after);
        const QString path{profile()};
        QFile file{path};
        if (!before.isNull())
        {
            QVERIFY(file.open(QIODevice::WriteOnly));
            QCOMPARE(file.write(before), before.size());
            file.close();
        }

        WorkflowWorkspaceWidget e{opts(path)};
        show(e);
        if (after.isNull())
            QVERIFY(file.remove());
        else
        {
            QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
            QCOMPARE(file.write(after), after.size());
            file.close();
        }
        const QJsonValue viewport{e.workspace()["viewport"]};
        QTest::keyClick(canvas(e), Qt::Key_Left);
        QVERIFY(e.workspace()["viewport"] != viewport);
        QVERIFY(banner(e).contains("Save project"));
        if (after.isNull())
        {
            QVERIFY(banner(e).contains("recovery file was removed"));
            QVERIFY(!file.exists());
        }
        else
        {
            QVERIFY(file.open(QIODevice::ReadOnly));
            QCOMPARE(file.readAll(), after);
        }
    }

    void recoveryWarningSurvivesRunRefreshes()
    {
        const QString path{profile()};
        WorkflowWorkspaceWidget e{opts(path)};
        show(e);
        QSignalSpy diagnostics{&e, &WorkflowWorkspaceWidget::diagnostic};
        QSignalSpy finished{&e, &WorkflowWorkspaceWidget::finished};
        // Another writer creates the recovery file after this window opens.
        const Object newer{sourceGraph("other", 11)};
        writeFile(path, newer);
        e.setLiveUpdates(true);
        QVERIFY(e.loadDocument(sourceGraph("current", 7)));
        const QString warning{banner(e)};
        QVERIFY(warning.contains("Save project"));
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 5000);
        QCOMPARE(banner(e), warning);
        e.setInputContext({{"revision", 2}});
        QCOMPARE(banner(e), warning);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 2, 5000);
        QCOMPARE(banner(e), warning);
        QCOMPARE(diagnostics.size(), 1);
        QCOMPARE(readFile(path), newer);

        // A validation issue and a failed save are separate diagnostics, in that order.
        Object invalid{opts().initialWorkflowData["graph"].toObject()};
        invalid["edges"] = Array{};
        QVERIFY(e.loadDocument(invalid));
        QCOMPARE(diagnostics.size(), 3);
        QVERIFY(diagnostics.at(1).first().toString().contains("connect input"));
        QCOMPARE(diagnostics.at(2).first().toString(), warning);
        QVERIFY(banner(e).contains("connect input") && banner(e).contains(warning));
        QVERIFY(!e.findChild<QPushButton*>("run")->isEnabled());
        // Restore the original file identity and retry with an edit that leaves validation unchanged.
        QVERIFY(QFile::remove(path));
        QTest::keyClick(canvas(e), Qt::Key_Left);
        QCOMPARE(banner(e), diagnostics.at(1).first().toString());
        QCOMPARE(workspaceOf(readFile(path)), e.workspace());
        e.undo();
        QVERIFY(banner(e).isEmpty());
    }

    void unchangedVersionlessRecoveryMigrates()
    {
        const QString path{profile()};
        const Object legacy{readFile(QString(FIXTURES) + "/reference-edited.json")};
        QVERIFY(!legacy.contains("autosaveRevision"));
        writeFile(path, legacy);
        WorkflowWorkspaceWidget e{opts(path)};
        show(e);
        QCOMPARE(e.workspace(), readWorkspace(legacy, false));
        QTest::keyClick(canvas(e), Qt::Key_Left);
        const Object migrated{readFile(path)};
        QVERIFY(!migrated.value("autosaveRevision").toString().isEmpty());
        QCOMPARE(workspaceOf(migrated), e.workspace());
    }

    void startupRecoveryWarningSurvivesLiveUpdates()
    {
        const QString path{profile()};
        const Object unsupported{{"projectVersion", 2}};
        writeFile(path, unsupported);
        QFile library{path + ".workflows.json"};
        QVERIFY(library.open(QIODevice::WriteOnly));
        QCOMPARE(library.write("{"), qint64{1});
        library.close();

        WorkflowWorkspaceWidgetOptions o{opts(path)};
        o.initialWorkflowData = sourceGraph("fallback", 7);
        o.liveUpdates = true;
        WorkflowWorkspaceWidget e{o};
        QSignalSpy finished{&e, &WorkflowWorkspaceWidget::finished};
        QSignalSpy diagnostics{&e, &WorkflowWorkspaceWidget::diagnostic};
        QVERIFY(banner(e).contains("Unreadable JSON file"));
        QVERIFY(banner(e).contains("Could not restore the last workspace"));
        show(e);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 5000);
        QCOMPARE(output(e, "source").toInt(), 7);
        QVERIFY(banner(e).contains(".unreadable"));
        e.setInputContext({{"revision", 2}});
        QVERIFY(banner(e).contains(".unreadable"));
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 2, 5000);
        QVERIFY(banner(e).contains(".unreadable"));
        QCOMPARE(readFile(path), unsupported);
        QTest::keyClick(canvas(e), Qt::Key_Left);
        QVERIFY(banner(e).isEmpty());
        QCOMPARE(diagnostics.size(), 0);
        QCOMPARE(workspaceOf(readFile(path)), e.workspace());
        QCOMPARE(readFile(path + ".unreadable"), unsupported);
    }

    void oversizedRecoveryKeepsPreviousBackup()
    {
        const QString path{profile()};
        const qint64 size{16 * 1024 * 1024 + 1};
        QFile oversized{path};
        QVERIFY(oversized.open(QIODevice::WriteOnly));
        QVERIFY(oversized.resize(size));
        oversized.close();
        QFile backup{path + ".unreadable"};
        const QByteArray previous{"Previous recovery backup"};
        QVERIFY(backup.open(QIODevice::WriteOnly));
        QCOMPARE(backup.write(previous), previous.size());
        backup.close();

        WorkflowWorkspaceWidget e{opts(path)};
        show(e);
        QVERIFY(banner(e).contains("at most 16 MiB"));
        e.setInputContext({{"revision", 2}});
        QVERIFY(banner(e).contains("at most 16 MiB"));
        QTest::keyClick(canvas(e), Qt::Key_Left);
        QVERIFY(banner(e).contains("Save project"));
        QCOMPARE(oversized.size(), size);
        QVERIFY(backup.open(QIODevice::ReadOnly));
        QCOMPARE(backup.readAll(), previous);
    }

    void projectGraphsAndMenu()
    {
        WorkflowWorkspaceWidget e{opts()};
        show(e);
        QPushButton* graphMenu{e.findChild<QPushButton*>("graphButton")};
        QVERIFY(graphMenu);
        QCOMPARE(graphMenu->accessibleName(), "Graph");
        QVERIFY(graphMenu->focusPolicy() & Qt::TabFocus);
        QVERIFY(graphMenu->isVisible()); // also for one graph: another can be added next to it
        QCOMPARE(listedGraphs(e).size(), 1);
        QCOMPARE(graphIds(e.project()), QStringList{"number-scale"});
        QCOMPARE(workspaceOf(e.project()), e.workspace());
        QSignalSpy projects{&e, &WorkflowWorkspaceWidget::projectChanged};
        QSignalSpy workspaceChanges{&e, &WorkflowWorkspaceWidget::workspaceChanged};
        QSignalSpy selections{&e, &WorkflowWorkspaceWidget::selectionChanged};
        Object first{e.activeGraph()};
        QVERIFY(e.loadDocument(twoGraphs(first)));
        QCOMPARE(projects.size(), 1);
        QCOMPARE(projects.last()[0].toJsonObject(), e.project());
        QCOMPARE(e.project()["id"].toString(), "pair");
        QCOMPARE(e.activeGraph(), first);
        QCOMPARE(workspaceOf(e.project()), e.workspace());
        QVERIFY(graphMenu->isVisible());
        QCOMPARE(listedGraphs(e).size(), 2);
        QCOMPARE(checkedGraph(e), "number-scale");
        // Run the Python graph and leave it: its result must not arrive in the other graph.
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        e.setInputContext({{"delay", .3}});
        e.start();
        workspaceChanges.clear();
        selections.clear();
        chooseGraph(e, "second");
        QCOMPARE(e.activeGraph(), sourceGraph("second", 5));
        QCOMPARE(activeGraph(e.project()), "second");
        QCOMPARE(workspaceOf(e.project()), e.workspace());
        QCOMPARE(projects.size(), 2);
        QCOMPARE(workspaceChanges.size(), 1);
        QCOMPARE(workspaceChanges.last()[0].toJsonObject(), e.workspace());
        QCOMPARE(selections.size(), 1);
        QCOMPARE(selections.last()[0].toString(), "source");
        QCOMPARE(e.findChild<QPushButton*>("run")->text(), "Run pipeline");
        QTest::qWait(700);
        QCOMPARE(done.size(), 0);
        QVERIFY(e.lastRun().isEmpty());
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QCOMPARE(e.lastRun()["outputs"].toObject()["source"].toInt(), 5);
        QVERIFY(e.setActiveGraph("number-scale"));
        QVERIFY(e.lastRun().isEmpty());
        QCOMPARE(checkedGraph(e), "number-scale");
        QCOMPARE(e.activeGraph(), first);
        // The current graph and an unknown graph change nothing.
        Object before{e.project()};
        projects.clear();
        workspaceChanges.clear();
        QVERIFY(e.setActiveGraph("number-scale"));
        QVERIFY(!e.setActiveGraph("missing"));
        QVERIFY(banner(e).contains("no graph missing"));
        Object twice{{"projectVersion", 1}, {"id", "twice"}, {"graphs", Array{first, first}}};
        QVERIFY(!e.loadDocument(twice));
        QVERIFY(banner(e).contains("Duplicate graph ID"));
        QVERIFY(!e.loadDocument(Object{{"projectVersion", 2}, {"id", "later"}, {"graphs", Array{first}}}));
        QCOMPARE(e.project(), before);
        QCOMPARE(projects.size(), 0);
        QCOMPARE(workspaceChanges.size(), 0);
        QCOMPARE(checkedGraph(e), "number-scale");
        QVERIFY(e.loadDocument(readFile(QString(FIXTURES) + "/../../examples/number.project.json")));
        QVERIFY(graphMenu->isVisible());
        QCOMPARE(listedGraphs(e).size(), 1);
        QCOMPARE(graphIds(e.project()), QStringList{"number-scale"});
    }

    void graphAndWorkspaceSnapshotsFollowTheProject()
    {
        WorkflowWorkspaceWidget e{opts()};
        show(e);
        const Object first{e.activeGraph()};
        QVERIFY(e.loadDocument(twoGraphs(first)));
        const Object originalProject{e.project()};
        const Object originalWorkspace{e.workspace()};
        const auto originalPanels{originalWorkspace.value("panels").toArray()};

        int workspaceChanges{0};
        connect(&e, &WorkflowWorkspaceWidget::workspaceChanged, this,
                [&](const Object& snapshot)
                {
                    ++workspaceChanges;
                    QCOMPARE(snapshot, e.workspace());
                    QCOMPARE(snapshot, workspaceOf(e.project()));
                    QCOMPARE(snapshot.value("graph").toObject(), e.activeGraph());
                });
        int projectChanges{0};
        connect(&e, &WorkflowWorkspaceWidget::projectChanged, this,
                [&](const Object& snapshot)
                {
                    ++projectChanges;
                    QCOMPARE(snapshot, e.project());
                    QCOMPARE(workspaceOf(snapshot), e.workspace());
                });

        QComboBox* panel{combo(e, "Viewer display")};
        QVERIFY(panel);
        const int inspector{panel->findData("inspector")};
        QVERIFY(inspector >= 0);
        emit panel->activated(inspector);
        const Array reordered{"graph", "inspector", "gantt", "viewer"};
        QCOMPARE(e.project().value("workspace").toObject().value("panels").toArray(), reordered);
        QCOMPARE(e.activeGraph(), first);
        QVERIFY(originalPanels != reordered);

        QVERIFY(e.setActiveGraph("second"));
        const Object second{sourceGraph("second", 5)};
        QCOMPARE(e.activeGraph(), second);
        QCOMPARE(e.workspace().value("panels").toArray(), reordered);
        QCOMPARE(e.workspace().value("selection").toString(), "source");
        setParam(e, "value", "6");
        QCOMPARE(e.activeGraph(), sourceGraph("second", 6));
        QCOMPARE(e.workspace().value("panels").toArray(), reordered);
        e.undo();
        QCOMPARE(e.activeGraph(), second);
        QVERIFY(e.setActiveGraph("number-scale"));
        QCOMPARE(e.activeGraph(), first);
        QCOMPARE(e.workspace().value("selection").toString(), "scale");
        QCOMPARE(e.workspace().value("panels").toArray(), reordered);
        QCOMPARE(workspaceChanges, 5);
        QCOMPARE(projectChanges, 5);
        QCOMPARE(originalProject.value("workspace").toObject().value("panels").toArray(), originalPanels);
        QCOMPARE(originalWorkspace.value("graph").toObject(), first);
    }

    void nestedEditsSupersedePendingNotifications()
    {
        WorkflowWorkspaceWidget e{opts()};
        show(e);
        const Object first{e.activeGraph()};
        QVERIFY(e.loadDocument(twoGraphs(first)));
        QSignalSpy projects{&e, &WorkflowWorkspaceWidget::projectChanged};
        QSignalSpy workspaces{&e, &WorkflowWorkspaceWidget::workspaceChanged};
        QSignalSpy selections{&e, &WorkflowWorkspaceWidget::selectionChanged};

        QMetaObject::Connection switchBack;
        switchBack = connect(
            &e, &WorkflowWorkspaceWidget::projectChanged, &e,
            [&](const Object& snapshot)
            {
                if (activeGraph(snapshot) != "second")
                    return;
                disconnect(switchBack);
                QVERIFY(e.setActiveGraph("number-scale"));
            },
            Qt::DirectConnection);
        QVERIFY(e.setActiveGraph("second"));
        QCOMPARE(e.activeGraph(), first);
        QCOMPARE(projects.size(), 2);
        QCOMPARE(workspaces.size(), 1);
        QCOMPARE(workspaces.first().first().toJsonObject(), e.workspace());
        QCOMPARE(selections.size(), 1);
        QCOMPARE(selections.first().first().toString(), "scale");

        projects.clear();
        workspaces.clear();
        QMetaObject::Connection undoOnChange;
        undoOnChange = connect(
            &e, &WorkflowWorkspaceWidget::workspaceChanged, &e,
            [&](const Object&)
            {
                disconnect(undoOnChange);
                e.undo();
            },
            Qt::DirectConnection);
        setParam(e, "factor", "9");
        QCOMPARE(e.activeGraph(), first);
        QCOMPARE(workspaces.size(), 2);
        QCOMPARE(projects.size(), 1);
        QCOMPARE(projects.first().first().toJsonObject(), e.project());

        // A diagnostic emitted from refresh can also replace the document before it reaches any
        // document-changed listeners. Its stale banner and Run state must not outlive the undo.
        projects.clear();
        workspaces.clear();
        QMetaObject::Connection undoOnDiagnostic;
        undoOnDiagnostic = connect(
            &e, &WorkflowWorkspaceWidget::diagnostic, &e,
            [&](const QString&)
            {
                disconnect(undoOnDiagnostic);
                e.undo();
            },
            Qt::DirectConnection);
        Object disconnected{first};
        disconnected["edges"] = Array{};
        Object view{e.workspace()};
        view["graph"] = disconnected;
        QVERIFY(e.loadDocument(view));
        QCOMPARE(e.activeGraph(), first);
        QCOMPARE(workspaces.size(), 1);
        QCOMPARE(projects.size(), 1);
        QVERIFY(e.findChild<QPushButton*>("run")->isEnabled());
        QVERIFY(banner(e).isEmpty());
    }

    void nestedChangesKeepPendingNotifications()
    {
        const QString file{profile()};
        WorkflowWorkspaceWidget e{opts(file)};
        show(e);
        QVERIFY(e.loadDocument(twoGraphs(e.activeGraph())));
        QSignalSpy projects{&e, &WorkflowWorkspaceWidget::projectChanged};
        QSignalSpy workspaces{&e, &WorkflowWorkspaceWidget::workspaceChanged};
        QSignalSpy selections{&e, &WorkflowWorkspaceWidget::selectionChanged};
        QSignalSpy modes{&e, &WorkflowWorkspaceWidget::useModeChanged};

        // A host can choose Use mode while switching graphs. Only the project changes again.
        QMetaObject::Connection enterUse;
        enterUse = connect(
            &e, &WorkflowWorkspaceWidget::projectChanged, &e,
            [&]
            {
                disconnect(enterUse);
                e.setUseMode(true);
            },
            Qt::DirectConnection);
        QVERIFY(e.setActiveGraph("second"));
        QVERIFY(e.useMode());
        QCOMPARE(modes.size(), 1);
        QCOMPARE(projects.size(), 2);
        QCOMPARE(projects.last().first().toJsonObject(), e.project());
        QCOMPARE(workspaces.size(), 1);
        QCOMPARE(workspaces.first().first().toJsonObject(), e.workspace());
        QCOMPARE(selections.size(), 1);
        QCOMPARE(selections.first().first().toString(), "source");
        Object saved{readFile(file)};
        saved.remove("autosaveRevision");
        QCOMPARE(saved, e.project());

        // Changing the destination viewport supersedes its pending workspace, but not its selection.
        projects.clear();
        workspaces.clear();
        selections.clear();
        QMetaObject::Connection pan;
        pan = connect(
            &e, &WorkflowWorkspaceWidget::projectChanged, &e,
            [&]
            {
                disconnect(pan);
                QTest::keyClick(canvas(e), Qt::Key_Left);
            },
            Qt::DirectConnection);
        QVERIFY(e.setActiveGraph("number-scale"));
        QVERIFY(!e.useMode());
        QCOMPARE(modes.size(), 2);
        QCOMPARE(projects.size(), 2);
        QCOMPARE(projects.last().first().toJsonObject(), e.project());
        QCOMPARE(workspaces.size(), 1);
        QCOMPARE(workspaces.first().first().toJsonObject(), e.workspace());
        QCOMPARE(selections.size(), 1);
        QCOMPARE(selections.first().first().toString(), "scale");
    }

    void undoStaysWithItsGraph()
    {
        WorkflowWorkspaceWidget e{opts()};
        show(e);
        Object first{e.activeGraph()};
        QPushButton* undo{button(e, "Undo")};
        QPushButton* redo{button(e, "Redo")};
        QVERIFY(undo && redo);
        QVERIFY(e.loadDocument(sourceGraph("number-scale", 1)));
        QVERIFY(undo->isEnabled());
        QVERIFY(e.loadDocument(twoGraphs(first)));
        QVERIFY(!undo->isEnabled()); // A loaded project starts a new history.
        QCOMPARE(e.workspace()["selection"].toString(), "scale");
        Object before{e.workspace()};
        QTest::keyClick(canvas(e), Qt::Key_Delete);
        Object edited{e.activeGraph()};
        QCOMPARE(edited["nodes"].toArray().size(), 1);
        QVERIFY(undo->isEnabled());
        QVERIFY(e.setActiveGraph("second"));
        Object second{e.activeGraph()};
        QVERIFY(!undo->isEnabled() && !redo->isEnabled());
        e.undo();
        QCOMPARE(e.activeGraph(), second);
        QCOMPARE(workspaceOf(e.project(), "number-scale")["graph"].toObject(), edited);
        Object changed{sourceGraph("second", 9)};
        QVERIFY(e.loadDocument(changed));
        QVERIFY(e.setActiveGraph("number-scale"));
        QVERIFY(undo->isEnabled() && !redo->isEnabled());
        e.undo();
        QCOMPARE(e.activeGraph(), first);
        QCOMPARE(e.workspace()["positions"], before["positions"]);
        QCOMPARE(workspaceOf(e.project(), "second")["graph"].toObject(), changed);
        QVERIFY(!undo->isEnabled() && redo->isEnabled());
        e.redo();
        QCOMPARE(e.activeGraph(), edited);
        // A replacement with another ID keeps the slot, its place in the project and its history.
        Object renamed{first};
        renamed["id"] = "renamed";
        QVERIFY(e.loadDocument(renamed));
        QCOMPARE(graphIds(e.project()), QStringList({"renamed", "second"}));
        QCOMPARE(activeGraph(e.project()), "renamed");
        e.undo();
        QCOMPARE(e.activeGraph(), edited);
        QCOMPARE(graphIds(e.project()), QStringList({"number-scale", "second"}));
        e.undo();
        QCOMPARE(e.activeGraph(), first);
        QVERIFY(e.setActiveGraph("second"));
        QVERIFY(undo->isEnabled());
        e.undo();
        QCOMPARE(e.activeGraph(), second);
        QCOMPARE(workspaceOf(e.project(), "number-scale")["graph"].toObject(), first);

        // A new edit clears only the active graph's redo entries. A viewport change clears neither.
        QVERIFY(redo->isEnabled());
        QVERIFY(e.setActiveGraph("number-scale"));
        QVERIFY(redo->isEnabled());
        QTest::keyClick(canvas(e), Qt::Key_Left);
        QVERIFY(redo->isEnabled());
        QVERIFY(e.loadDocument(sourceGraph("number-scale", 11)));
        QVERIFY(!redo->isEnabled());
        QVERIFY(e.setActiveGraph("second"));
        QVERIFY(redo->isEnabled());
        e.redo();
        QCOMPARE(e.activeGraph(), changed);
    }

    void projectRecovery()
    {
        QString file{profile()};
        Object saved;
        {
            WorkflowWorkspaceWidget e{opts(file)};
            show(e);
            Object p{twoGraphs(e.activeGraph())};
            p["components"] = Array{Object{{"id", "later"}, {"kind", "subgraph"}}};
            p["extension"] = Object{{"keep", true}};
            auto state{p["workspace"].toObject()};
            auto views{state["graphs"].toObject()};
            views["second"] = Object{{"selection", "source"}, {"note", "kept"}};
            state["graphs"] = views;
            state["later"] = 3;
            p["workspace"] = state;
            p["autosaveRevision"] = "foreign";
            QVERIFY(e.loadDocument(p));
            QVERIFY(e.setActiveGraph("second"));
            QVERIFY(e.loadDocument(sourceGraph("second", 9)));
            QTest::keyClick(canvas(e), Qt::Key_Left);
            saved = e.project();
            QVERIFY(!saved.contains("autosaveRevision"));
            QCOMPARE(saved["components"], p["components"]);
            QCOMPARE(saved["extension"], p["extension"]);
            state = saved["workspace"].toObject();
            QCOMPARE(state["later"].toInt(), 3);
            QCOMPARE(state["graphs"].toObject()["second"].toObject()["note"].toString(), "kept");
            Object disk{readFile(file)};
            QVERIFY(!disk["autosaveRevision"].toString().isEmpty());
            QVERIFY(disk["autosaveRevision"].toString() != "foreign");
            disk.remove("autosaveRevision");
            QCOMPARE(disk, saved);
        }
        WorkflowWorkspaceWidget reopened{opts(file)};
        show(reopened);
        QVERIFY(banner(reopened).isEmpty());
        QCOMPARE(reopened.project(), saved);
        QCOMPARE(graphIds(reopened.project()), QStringList({"number-scale", "second"}));
        QCOMPARE(reopened.activeGraph(), sourceGraph("second", 9));
        QCOMPARE(reopened.workspace(), workspaceOf(saved, "second"));
        QPushButton* graphMenu{reopened.findChild<QPushButton*>("graphButton")};
        QVERIFY(graphMenu->isVisible());
        QCOMPARE(checkedGraph(reopened), "second");
        QVERIFY(reopened.setActiveGraph("number-scale"));
        QCOMPARE(reopened.workspace(), workspaceOf(saved, "number-scale"));
        QCOMPARE(activeGraph(readProject(readFile(file), false)), "number-scale");
    }

    void oversizedAutosaveKeepsRevisionForRetry()
    {
        const QString path{profile()};
        const Object nextGraph{sourceGraph("number-scale", 9)};
        Object saved;
        {
            WorkflowWorkspaceWidget e{opts(path)};
            show(e);
            QTest::keyClick(canvas(e), Qt::Key_Left);
            const QString revision{readFile(path)["autosaveRevision"].toString()};
            QVERIFY(!revision.isEmpty());

            QFile recovery{path};
            QVERIFY(recovery.open(QIODevice::ReadOnly));
            const QByteArray original{recovery.readAll()};
            recovery.close();

            Object oversized{nextGraph};
            oversized["extension"] = QString(16 * 1024 * 1024, QChar('x'));
            QSignalSpy diagnostics{&e, &WorkflowWorkspaceWidget::diagnostic};
            QVERIFY(e.loadDocument(oversized));
            QVERIFY(e.activeGraph() == oversized);
            QCOMPARE(diagnostics.size(), 1);
            QVERIFY(diagnostics.first().first().toString().contains("16 MiB"));
            QVERIFY(banner(e).contains("16 MiB"));
            QVERIFY(recovery.open(QIODevice::ReadOnly));
            QCOMPARE(recovery.readAll(), original);
            recovery.close();

            QVERIFY(e.loadDocument(nextGraph));
            QCOMPARE(e.activeGraph(), nextGraph);
            QCOMPARE(diagnostics.size(), 1);
            saved = e.project();
            Object disk{readFile(path)};
            const QString retriedRevision{disk.take("autosaveRevision").toString()};
            QVERIFY(!retriedRevision.isEmpty());
            QVERIFY(retriedRevision != revision);
            QCOMPARE(disk, saved);
        }

        WorkflowWorkspaceWidget reopened{opts(path)};
        show(reopened);
        QVERIFY(banner(reopened).isEmpty());
        QCOMPARE(reopened.project(), saved);
        QCOMPARE(reopened.activeGraph(), nextGraph);
    }

    void legacyAutosaveMigrates()
    {
        QString file{profile()};
        Object legacy{readFile(QString(FIXTURES) + "/reference-edited.json")};
        Object expected{readWorkspace(legacy, false)};
        legacy["autosaveRevision"] = "legacy";
        writeFile(file, legacy);
        WorkflowWorkspaceWidget e{opts(file)};
        show(e);
        QVERIFY(!banner(e).contains("restore"));
        QCOMPARE(e.workspace(), expected);
        QCOMPARE(graphIds(e.project()), QStringList{"near-side-comparison"});
        QVERIFY(!e.project().contains("autosaveRevision"));
        QTest::keyClick(canvas(e), Qt::Key_Left);
        QVERIFY(!banner(e).contains("Another window"));
        Object disk{readFile(file)};
        QCOMPARE(disk["projectVersion"].toInt(), 1);
        QVERIFY(!disk.contains("workspaceVersion"));
        QVERIFY(disk["autosaveRevision"].toString() != "legacy");
        QCOMPARE(workspaceOf(readProject(disk, false)), e.workspace());
        Object moved{expected};
        auto view{moved["viewport"].toObject()};
        view["x"] = view["x"].toDouble() + 45;
        moved["viewport"] = view;
        QCOMPARE(e.workspace(), moved);
    }

    void presetActivationRecoversFromMalformedGraph()
    {
        const QString file{profile()};
        WorkflowWorkspaceWidgetOptions options{opts(file)};
        options.initialWorkflowData["row"] = 61;
        options.initialWorkflowData["column"] = 59;
        options.initialWorkflowData["panels"] = Array{"graph", "inspector", "gantt", "viewer"};
        const Object available{sourceGraph("available", 9)};
        Object unavailable{sourceGraph("unavailable", 5)};
        auto missingNode{unavailable["nodes"].toArray().first().toObject()};
        missingNode["stepType"] = ref("number.unavailable");
        unavailable["nodes"] = Array{missingNode};
        options.presets.insert("Malformed preset", {});
        options.presets.insert("Available preset", available);
        options.presets.insert("Unavailable preset", unavailable);
        WorkflowWorkspaceWidget workspaceWidget{std::move(options)};
        show(workspaceWidget);
        QMenu* workflows{workspaceWidget.findChild<QMenu*>("workflowMenu")};
        QVERIFY(workflows);
        const auto action{[workflows](const QString& name) -> QAction*
                          {
                              for (QAction* entry : workflows->actions())
                                  if (entry->data().toString() == name)
                                      return entry;
                              return nullptr;
                          }};
        QAction* malformed{action("Malformed preset")};
        QAction* valid{action("Available preset")};
        QAction* unregistered{action("Unavailable preset")};
        QVERIFY(malformed && valid && unregistered);
        QTest::keyClick(canvas(workspaceWidget), Qt::Key_Left);
        const Object before{workspaceWidget.project()};
        const Object saved{readFile(file)};
        const Object view{workspaceWidget.workspace()};
        QSignalSpy diagnostics{&workspaceWidget, &WorkflowWorkspaceWidget::diagnostic};
        QSignalSpy changes{&workspaceWidget, &WorkflowWorkspaceWidget::workspaceChanged};
        QSignalSpy finished{&workspaceWidget, &WorkflowWorkspaceWidget::finished};
        workspaceWidget.start();
        malformed->trigger();
        QCOMPARE(diagnostics.size(), 1);
        QVERIFY(!malformed->isChecked());
        QCOMPARE(workspaceWidget.project(), before);
        QCOMPARE(readFile(file), saved);
        QCOMPARE(changes.size(), 0);
        QVERIFY(!button(workspaceWidget, "Undo")->isEnabled());
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 5000);
        QCOMPARE(output(workspaceWidget, "scale").toInt(), 21);

        valid->trigger();
        QVERIFY(valid->isChecked());
        QCOMPARE(workspaceWidget.activeGraph(), available);
        for (const char* key : {"panels", "row", "column"})
            QCOMPARE(workspaceWidget.workspace().value(key), view.value(key));
        workspaceWidget.undo();
        QCOMPARE(workspaceWidget.activeGraph(), view["graph"].toObject());
        for (const char* key : {"panels", "row", "column"})
            QCOMPARE(workspaceWidget.workspace().value(key), view.value(key));
        unregistered->trigger();
        QVERIFY(unregistered->isChecked());
        QCOMPARE(workspaceWidget.activeGraph(), unavailable);
        QVERIFY(banner(workspaceWidget).contains("missing step type"));
        QVERIFY(!button(workspaceWidget, "Run pipeline")->isEnabled());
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
        auto nodes{graph["nodes"].toArray()};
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
        QCOMPARE(graphView(workspaceWidget.project())["viewport"].toObject()["x"].toDouble(), viewport["x"].toDouble() + 45);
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
            auto graphs{options.initialWorkflowData["graphs"].toArray()};
            auto graph{graphs.first().toObject()};
            auto edges{graph["edges"].toArray()};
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

    void newGraphWithoutRegisteredStepsIsRefused()
    {
        WorkflowWorkspaceWidgetOptions options{opts()};
        options.registry = {};
        WorkflowWorkspaceWidget workspaceWidget{std::move(options)};
        show(workspaceWidget);
        QAction* newGraph{entry(workspaceWidget.findChild<QMenu*>("graphMenu"), "New graph…")};
        QVERIFY(newGraph && newGraph->isEnabled());
        const Object previous{workspaceWidget.project()};
        QSignalSpy diagnostics{&workspaceWidget, &WorkflowWorkspaceWidget::diagnostic};
        enterText("empty-graph");
        newGraph->trigger();
        QCOMPARE(diagnostics.size(), 1);
        QVERIFY(banner(workspaceWidget).contains("Register a step with an algorithm"));
        QCOMPARE(workspaceWidget.project(), previous);
    }

    void aWorkspaceLoadRestoresOnlyTheFieldsItChanged_data()
    {
        QTest::addColumn<QString>("changedField");
        QTest::newRow("divider") << QString{"column"};
        QTest::newRow("viewport") << QString{"viewport"};
        QTest::newRow("selection") << QString{"selection"};
        QTest::newRow("panels") << QString{"panels"};
    }

    void aWorkspaceLoadRestoresOnlyTheFieldsItChanged()
    {
        QFETCH(QString, changedField);
        WorkflowWorkspaceWidget workspaceWidget{opts()};
        show(workspaceWidget);
        const Object before{workspaceWidget.workspace()};
        Object loaded{before};
        if (changedField == "column")
            loaded[changedField] = 67;
        else if (changedField == "viewport")
            loaded[changedField] = Object{{"x", 23}, {"y", 9}, {"scale", 1}};
        else if (changedField == "selection")
            loaded[changedField] = QJsonValue::Null;
        else
            loaded[changedField] = Array{"graph", "inspector", "gantt", "viewer"};
        QVERIFY(workspaceWidget.loadDocument(before));
        QVERIFY(!button(workspaceWidget, "Undo")->isEnabled());
        QVERIFY(workspaceWidget.loadDocument(loaded));
        QCOMPARE(workspaceWidget.workspace(), loaded);
        QVERIFY(button(workspaceWidget, "Undo")->isEnabled());
        workspaceWidget.setUseMode(true);
        workspaceWidget.undo();
        QCOMPARE(workspaceWidget.workspace(), before);
        QVERIFY(workspaceWidget.useMode());
        QVERIFY(!button(workspaceWidget, "Undo")->isEnabled());
        workspaceWidget.redo();
        QCOMPARE(workspaceWidget.workspace(), loaded);
        QVERIFY(workspaceWidget.useMode());
    }

    void loadHistoryKeepsNewerSharedLayoutChanges()
    {
        WorkflowWorkspaceWidget workspaceWidget{opts()};
        show(workspaceWidget);
        QVERIFY(workspaceWidget.loadDocument(twoGraphs(workspaceWidget.activeGraph())));
        const QString first{activeGraph(workspaceWidget.project())};
        const Object before{workspaceWidget.workspace()};
        Object loaded{before};
        loaded["row"] = 65;
        loaded["column"] = 66;
        loaded["viewport"] = Object{{"x", 21}, {"y", 17}, {"scale", .64}};
        QVERIFY(workspaceWidget.loadDocument(loaded));
        QVERIFY(workspaceWidget.setActiveGraph("second"));
        QWidget* rowHandle{nullptr};
        for (QWidget* child : workspaceWidget.findChildren<QWidget*>())
            if (child->accessibleName() == "Resize rows")
                rowHandle = child;
        QVERIFY(rowHandle && rowHandle->isVisible());
        QTest::keyClick(rowHandle, Qt::Key_Up);
        const QJsonValue newerRow{workspaceWidget.workspace().value("row")};
        QVERIFY(newerRow != loaded["row"]);
        QVERIFY(workspaceWidget.setActiveGraph(first));
        workspaceWidget.undo();
        QCOMPARE(workspaceWidget.workspace().value("row"), newerRow);
        QCOMPARE(workspaceWidget.workspace().value("column"), before["column"]);
        QCOMPARE(workspaceWidget.workspace().value("viewport"), before["viewport"]);
        workspaceWidget.redo();
        QCOMPARE(workspaceWidget.workspace().value("row"), newerRow);
        QCOMPARE(workspaceWidget.workspace().value("column"), loaded["column"]);
        QCOMPARE(workspaceWidget.workspace().value("viewport"), loaded["viewport"]);

        QVERIFY(workspaceWidget.setActiveGraph("second"));
        QVERIFY(!button(workspaceWidget, "Undo")->isEnabled());
        QVERIFY(workspaceWidget.setActiveGraph(first));
        QVERIFY(button(workspaceWidget, "Undo")->isEnabled());
        QVERIFY(workspaceWidget.loadDocument(workspaceWidget.project()));
        QVERIFY(!button(workspaceWidget, "Undo")->isEnabled());
    }

    void graphIdCollisionIsRejected()
    {
        WorkflowWorkspaceWidgetOptions o{opts(profile())};
        Object taken{sourceGraph("second", 9)};
        o.presets.insert("Taken", taken);
        WorkflowWorkspaceWidget e{o};
        show(e);
        Object first{e.activeGraph()};
        QVERIFY(e.loadDocument(twoGraphs(first)));
        auto preset{[&]() -> QAction*
                    {
                        for (QMenu* m : e.findChildren<QMenu*>())
                            for (QAction* a : m->actions())
                                if (a->text() == "Taken")
                                    return a;
                        return nullptr;
                    }};
        Object before{e.project()};
        Object disk{readFile(o.autosaveFile)};
        QSignalSpy projects{&e, &WorkflowWorkspaceWidget::projectChanged};
        QSignalSpy workspaceChanges{&e, &WorkflowWorkspaceWidget::workspaceChanged};
        QSignalSpy diagnostics{&e, &WorkflowWorkspaceWidget::diagnostic};
        QVERIFY(!e.loadDocument(taken));
        QVERIFY(banner(e).contains("already has a graph with the ID second"));
        QVERIFY(e.findChild<QLabel*>("banner")->isVisible());
        QCOMPARE(diagnostics.size(), 1);
        QVERIFY(preset());
        QVERIFY(!preset()->isChecked());
        preset()->trigger();
        QVERIFY(!preset()->isChecked());
        QCOMPARE(diagnostics.size(), 2);
        QVERIFY(banner(e).contains("already has a graph with the ID second"));
        QCOMPARE(e.project(), before);
        QCOMPARE(e.activeGraph(), first);
        QCOMPARE(projects.size(), 0);
        QCOMPARE(workspaceChanges.size(), 0);
        QCOMPARE(readFile(o.autosaveFile), disk);
        QVERIFY(!button(e, "Undo")->isEnabled());
        e.undo();
        QCOMPARE(e.project(), before);

        QStringList notifications;
        const auto checkDocument{[&]
                                 {
                                     QCOMPARE(workspaceOf(e.project()), e.workspace());
                                     QCOMPARE(e.workspace()["graph"].toObject(), e.activeGraph());
                                     Object saved{readFile(o.autosaveFile)};
                                     saved.remove("autosaveRevision");
                                     QCOMPARE(saved, e.project());
                                 }};
        connect(&e, &WorkflowWorkspaceWidget::projectChanged, this,
                [&](const Object& reported)
                {
                    notifications << "project";
                    QCOMPARE(reported, e.project());
                    checkDocument();
                });
        connect(&e, &WorkflowWorkspaceWidget::workspaceChanged, this,
                [&](const Object& reported)
                {
                    notifications << "workspace";
                    QCOMPARE(reported, e.workspace());
                    checkDocument();
                });
        // In the graph that owns the ID the same choice is an ordinary edit.
        QVERIFY(e.setActiveGraph("second"));
        QCOMPARE(notifications, QStringList({"project", "workspace"}));
        notifications.clear();
        preset()->trigger();
        QVERIFY(preset()->isChecked());
        QCOMPARE(notifications, QStringList({"workspace", "project"}));
        QCOMPARE(e.activeGraph(), taken);
        QCOMPARE(graphIds(e.project()), QStringList({"number-scale", "second"}));
        notifications.clear();
        preset()->trigger();
        QVERIFY(preset()->isChecked());
        QVERIFY(notifications.isEmpty());
        // Undo cannot bring back an ID that another graph took in the meantime.
        Object renamed{taken};
        renamed["id"] = "renamed";
        QVERIFY(e.loadDocument(renamed));
        QVERIFY(e.setActiveGraph("number-scale"));
        QVERIFY(e.loadDocument(sourceGraph("second", 2)));
        QVERIFY(e.setActiveGraph("renamed"));
        before = e.project();
        projects.clear();
        workspaceChanges.clear();
        e.undo();
        QVERIFY(banner(e).contains("already has a graph with the ID second"));
        QCOMPARE(e.project(), before);
        QCOMPARE(projects.size(), 0);
        QCOMPARE(workspaceChanges.size(), 0);
        QVERIFY(button(e, "Undo")->isEnabled() && !button(e, "Redo")->isEnabled());
        QVERIFY(e.removeGraph("second"));
        e.undo();
        QCOMPARE(e.activeGraph(), taken);
        e.redo();
        QCOMPARE(e.activeGraph(), renamed);
    }

    void referenceRoundTrip()
    {
        WorkflowWorkspaceWidget e{opts()};
        show(e);
        Object original{e.workspace()};
        Object w{readFile(QString(FIXTURES) + "/reference-edited.json")};
        QVERIFY(e.loadDocument(w));
        QCOMPARE(e.workspace(), w);
        QSignalSpy diagnostics{&e, &WorkflowWorkspaceWidget::diagnostic};
        e.start();
        QVERIFY(diagnostics.size() > 0);
        QVERIFY(diagnostics.last()[0].toString().contains("missing step type"));
        QTest::keyClick(canvas(e), Qt::Key_Left);
        Object expected{w};
        auto v{w["viewport"].toObject()};
        v["x"] = v["x"].toDouble() + 45;
        expected["viewport"] = v;
        QCOMPARE(e.workspace(), expected);
        QString output{qEnvironmentVariable("SMARTFLOW_ROUNDTRIP_FILE", tmp.filePath("roundtrip.json"))};
        writeFile(output, e.workspace());
        QCOMPARE(readWorkspace(readFile(output)), expected);
        e.undo();
        QCOMPARE(e.activeGraph(), original["graph"].toObject());
        e.redo();
        QCOMPARE(e.activeGraph(), w["graph"].toObject());
    }

    void mixedRunCancelError()
    {
        WorkflowWorkspaceWidget e{opts()};
        show(e);
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        int heartbeats{0};
        QTimer timer;
        timer.setInterval(5);
        connect(&timer, &QTimer::timeout, &e, [&] { ++heartbeats; });
        timer.start();
        bool partial{false};
        connect(&e, &WorkflowWorkspaceWidget::progress, &e,
                [&](Object snap)
                { partial |= snap.value("nodes").toObject().value("scale").toObject().value("preview") == 7; });
        e.setInputContext({{"delay", .35}});
        e.start();
        QTimer::singleShot(80, &e, &WorkflowWorkspaceWidget::cancel);
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QCOMPARE(e.lastRun()["phase"].toString(), "cancelled");
        QVERIFY(heartbeats > 1);
        e.start();
        e.setInputContext({{"delay", .01}});
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 2, 5000);
        QCOMPARE(e.lastRun()["outputs"].toObject()["scale"].toInt(), 21);
        QVERIFY(partial);
        QTest::qWait(380);
        QCOMPARE(done.size(), 2);
        QTreeWidget* tree{e.findChild<QTreeWidget*>("ganttRows")};
        QVERIFY(tree->topLevelItemCount() == 2);
        QWidget* tools{e.findChild<QWidget*>("timelineTools")};
        QVERIFY(tools);
        QPushButton* zoomIn{nullptr};
        QPushButton* fit{nullptr};
        for (QPushButton* button : tools->findChildren<QPushButton*>())
        {
            if (button->text() == "+")
                zoomIn = button;
            if (button->text() == "Fit run")
                fit = button;
        }
        QVERIFY(zoomIn && fit);
        const int initialWidth{tree->columnWidth(2)};
        zoomIn->click();
        QCOMPARE(tree->columnWidth(2), initialWidth * 2);
        QCOMPARE(tree->topLevelItemCount(), 2);
        fit->click();
        QCOMPARE(tree->columnWidth(2), initialWidth);
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, tree->visualItemRect(tree->topLevelItem(0)).center());
        QCOMPARE(e.workspace()["selection"].toString(), "source");
        e.setInputContext({{"fail", true}});
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 3, 5000);
        auto reason{e.lastRun()["nodes"].toObject()["scale"].toObject()["reason"].toString()};
        QVERIFY(reason.contains("deliberate test error"));
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, tree->visualItemRect(tree->topLevelItem(1)).center());
        bool visible{false};
        for (QLabel* l : e.findChildren<QLabel*>())
            visible |= l->isVisible() && l->text().contains("deliberate test error");
        QVERIFY(visible);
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
        auto* brand{workspaceWidget.findChild<QLabel*>("brand")};
        auto* useResult{workspaceWidget.findChild<QLabel*>("useResult")};
        QVERIFY(mode && run && brand && useResult);
        QVERIFY(workspaceWidget.isAncestorOf(viewer));
        const QList<QWidget*> controls{mode, run, viewer, brand, useResult};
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

    void compactHeaderMenusAndSettings()
    {
        WorkflowWorkspaceWidgetOptions o{lab()};
        const QString longId{"graph-" + QString(74, 'x')};
        o.initialWorkflowData = twoGraphs(sourceGraph(longId, 7));
        o.presets.insert("Nine", sourceGraph("preset", 9));
        WorkflowWorkspaceWidget e{o};
        show(e);
        QWidget* header{e.findChild<QWidget*>("workspaceWidgetHeader")};
        QPushButton* graph{e.findChild<QPushButton*>("graphButton")};
        QPushButton* settings{e.findChild<QPushButton*>("runSettingsButton")};
        QWidget* popup{e.findChild<QWidget*>("runSettingsPanel")};
        QPushButton* run{e.findChild<QPushButton*>("run")};
        QComboBox* mode{e.findChild<QComboBox*>("executionMode")};
        QSpinBox* threads{e.findChild<QSpinBox*>("threadCount")};
        QCheckBox* live{e.findChild<QCheckBox*>("liveUpdates")};
        QVERIFY(header && graph && settings && popup && run && mode && threads && live);
        QVERIFY(!e.findChild<QComboBox*>("graphSelector"));
        QVERIFY(!e.findChild<QPushButton*>("componentsButton"));
        QCOMPARE(e.findChildren<QComboBox*>("executionMode").size(), 1);
        QCOMPARE(e.findChildren<QSpinBox*>("threadCount").size(), 1);
        QCOMPARE(e.findChildren<QCheckBox*>("liveUpdates").size(), 1);
        QVERIFY(!popup->isVisible() && !mode->isVisible());
        QCOMPARE(graph->accessibleName(), "Graph");
        QVERIFY(graph->toolTip().contains(longId));
        QCOMPARE(checkedGraph(e), longId);
        auto fits{[&]
                  {
                      QCOMPARE(header->height(), 40);
                      for (QWidget* control : header->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly))
                      {
                          if (!control->isVisible() || control->width() == 0)
                              continue;
                          QVERIFY(header->rect().contains(control->geometry()));
                          if (qobject_cast<QPushButton*>(control) || qobject_cast<QComboBox*>(control))
                              QCOMPARE(control->height(), 32);
                      }
                      QVERIFY(graph->width() <= 280);
                      QVERIFY(graph->geometry().right() < run->geometry().left());
                      QVERIFY(run->geometry().right() < settings->geometry().left());
                  }};
        for (int width : {1000, 1440})
        {
            e.resize(width, 940);
            QCoreApplication::processEvents();
            QCOMPARE(e.width(), width);
            fits();
        }
        // Enter the visible Graph menu and its checked graph list entirely with the keyboard.
        QTimer::singleShot(0, &e,
                           [&]
                           {
                               QMenu* choices{e.findChild<QMenu*>("graphChoices")};
                               QMenu* menu{graph->menu()};
                               QVERIFY(menu->isVisible());
                               menu->setActiveAction(choices->menuAction());
                               QTest::keyClick(menu, Qt::Key_Right);
                               QTRY_VERIFY(choices->isVisible());
                               choices->setActiveAction(entry(choices, "second"));
                               QTest::keyClick(choices, Qt::Key_Return);
                           });
        graph->setFocus();
        QTest::keyClick(graph, Qt::Key_Space);
        QTRY_COMPARE(activeGraph(e.project()), "second");
        QTRY_VERIFY(!graph->menu()->isVisible());
        QCOMPARE(checkedGraph(e), "second");
        QVERIFY(entry(graph->menu(), "Workflows"));
        QVERIFY(entry(graph->menu(), "Components"));
        QTimer::singleShot(0, &e,
                           [&]
                           {
                               QMenu* workflows{e.findChild<QMenu*>("workflowMenu")};
                               QMenu* menu{graph->menu()};
                               QVERIFY(menu->isVisible());
                               menu->setActiveAction(workflows->menuAction());
                               QTest::keyClick(menu, Qt::Key_Right);
                               QTRY_VERIFY(workflows->isVisible());
                               workflows->setActiveAction(entry(workflows, "Nine"));
                               QTest::keyClick(workflows, Qt::Key_Return);
                           });
        graph->setFocus();
        QTest::keyClick(graph, Qt::Key_Space);
        QTRY_COMPARE(activeGraph(e.project()), "preset");
        QTRY_VERIFY(!graph->menu()->isVisible());
        QCOMPARE(findNode(e.activeGraph(), "source")["params"].toObject()["value"].toInt(), 9);
        QVERIFY(entry(e.findChild<QMenu*>("workflowMenu"), "Nine")->isChecked());
        e.setUseMode(true);
        QVERIFY(graph->isVisible());
        QVERIFY(!entry(graph->menu(), "New graph…")->isVisible());
        QVERIFY(!entry(graph->menu(), "Remove graph")->isVisible());
        QVERIFY(!entry(graph->menu(), "Workflows")->isVisible());
        QVERIFY(!entry(graph->menu(), "Components")->isVisible());
        chooseGraph(e, longId);
        QCOMPARE(activeGraph(e.project()), longId);
        e.setUseMode(false);
        QVERIFY(entry(graph->menu(), "Workflows")->isVisible());
        // The popup contains the real controls; Enter commits the budget, Escape returns focus.
        settings->setFocus();
        QTest::keyClick(settings, Qt::Key_Space);
        QTRY_VERIFY(popup->isVisible());
        QCOMPARE(QApplication::focusWidget(), mode);
        QTest::keyClick(mode, Qt::Key_End);
        QVERIFY(e.executionOptions().mode == ExecutionOptions::Parallel);
        QTest::keyClick(mode, Qt::Key_Tab);
        QCOMPARE(QApplication::focusWidget(), threads);
        threads->selectAll();
        QTest::keyClicks(threads, "4");
        QTest::keyClick(threads, Qt::Key_Return);
        QCOMPARE(e.executionOptions().maxThreads, 4);
        QTest::keyClick(threads, Qt::Key_Escape);
        QVERIFY(!popup->isVisible() && !settings->isChecked());
        QTRY_COMPARE(e.focusWidget(), settings);
        // The offscreen plugin leaves the hidden popup active. Simulate the native window activation
        // separately; returning focus must not activate another window in application code.
        QApplication::setActiveWindow(&e);
        QCOMPARE(QApplication::focusWidget(), settings);
        openSettings(e);
        threads->setFocus();
        threads->selectAll();
        QTest::keyClicks(threads, "5");
        // A popup dismissal commits an unfinished spinbox edit exactly once.
        popup->hide();
        QTRY_COMPARE(e.executionOptions().maxThreads, 5);
        QTRY_COMPARE(e.focusWidget(), settings);
        QApplication::setActiveWindow(&e);
        QCOMPARE(QApplication::focusWidget(), settings);
        // The narrow header also retains the action and accessible name through cancellation.
        const Object slow{graphOf(longId,
                                  {node("source", "number.source", "constant", {{"value", 7}}),
                                   node("slow", "lab.slow", "only", {{"factor", 3}})},
                                  {wire("source", "number", "slow")})};
        QVERIFY(e.loadDocument(slow));
        e.resize(1000, 940);
        held = true;
        e.start();
        QVERIFY(reaches(e, "slow", "running"));
        fits();
        QCOMPARE(run->accessibleName(), "Cancel pipeline");
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        QTest::mouseClick(run, Qt::LeftButton);
        QCOMPARE(run->accessibleName(), "Cancelling…");
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        held = false;
        QCOMPARE(run->accessibleName(), "Run pipeline");
        fits();
    }

    void schedulingControls()
    {
        QString file{profile()};
        WorkflowWorkspaceWidgetOptions o{opts(file)};
        o.execution = {ExecutionOptions::Parallel, 200};
        WorkflowWorkspaceWidget e{o};
        show(e);
        openSettings(e);
        QComboBox* mode{e.findChild<QComboBox*>("executionMode")};
        QSpinBox* threads{e.findChild<QSpinBox*>("threadCount")};
        QCheckBox* live{e.findChild<QCheckBox*>("liveUpdates")};
        QPushButton* run{e.findChild<QPushButton*>("run")};
        QVERIFY(mode && threads && live && run);
        QCOMPARE(mode->accessibleName(), "Execution mode");
        QCOMPARE(threads->accessibleName(), "Threads");
        QCOMPARE(live->text().remove('&'), "Live updates");
        QCOMPARE(items(mode), QStringList({"Sequential", "Parallel"}));
        for (QWidget* control : QList<QWidget*>{mode, threads, live})
        {
            QVERIFY(control->isVisible());
            QVERIFY(control->focusPolicy() & Qt::TabFocus);
            QVERIFY(!control->toolTip().isEmpty());
        }
        // The controls follow the options, bounded to 1..64 threads.
        QCOMPARE(mode->currentText(), "Parallel");
        QCOMPARE(threads->minimum(), 1);
        QCOMPARE(threads->maximum(), 64);
        QCOMPARE(threads->value(), 64);
        QVERIFY(threads->isEnabled());
        QVERIFY(e.executionOptions().mode == ExecutionOptions::Parallel);
        QCOMPARE(e.executionOptions().maxThreads, 64);
        QVERIFY(!live->isChecked() && !e.liveUpdates());
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        QSignalSpy workspaceChanges{&e, &WorkflowWorkspaceWidget::workspaceChanged};
        QSignalSpy projects{&e, &WorkflowWorkspaceWidget::projectChanged};
        e.setExecutionOptions({ExecutionOptions::Sequential, 0});
        QCOMPARE(mode->currentText(), "Sequential");
        QCOMPARE(threads->value(), 1);
        QVERIFY(!threads->isEnabled());
        QVERIFY(e.executionOptions().mode == ExecutionOptions::Sequential);
        QCOMPARE(e.executionOptions().maxThreads, 1);
        // Choosing Parallel in the selector starts with one thread per core. The API keeps one thread.
        QTest::keyClick(mode, Qt::Key_Down);
        QVERIFY(e.executionOptions().mode == ExecutionOptions::Parallel);
        QCOMPARE(e.executionOptions().maxThreads, qBound(1, QThread::idealThreadCount(), 64));
        QCOMPARE(threads->value(), e.executionOptions().maxThreads);
        e.setExecutionOptions({ExecutionOptions::Parallel, 1});
        QCOMPARE(e.executionOptions().maxThreads, 1);
        QCOMPARE(threads->value(), 1);
        QVERIFY(threads->isEnabled());
        e.setExecutionOptions({ExecutionOptions::Parallel, 65});
        QCOMPARE(e.executionOptions().maxThreads, 64);
        QCOMPARE(threads->value(), 64);
        // The API follows the controls, driven from the keyboard.
        QTest::keyClick(mode, Qt::Key_Up);
        QVERIFY(e.executionOptions().mode == ExecutionOptions::Sequential);
        QVERIFY(!threads->isEnabled());
        QTest::keyClick(mode, Qt::Key_Down);
        QVERIFY(e.executionOptions().mode == ExecutionOptions::Parallel);
        QVERIFY(threads->isEnabled());
        QTest::keyClick(threads, Qt::Key_Down);
        QCOMPARE(e.executionOptions().maxThreads, 63);
        threads->setFocus();
        threads->selectAll();
        QTest::keyClicks(threads, "12");
        QCOMPARE(e.executionOptions().maxThreads, 63); // a typed number applies once it is entered
        QTest::keyClick(threads, Qt::Key_Return);
        QCOMPARE(e.executionOptions().maxThreads, 12);
        threads->setValue(500);
        QCOMPARE(e.executionOptions().maxThreads, 64);
        // Live updates that are switched off again before the pause ends never run.
        QTest::keyClick(live, Qt::Key_Space);
        QVERIFY(e.liveUpdates());
        QTest::keyClick(live, Qt::Key_Space);
        QVERIFY(!e.liveUpdates());
        e.setLiveUpdates(true);
        QVERIFY(live->isChecked());
        e.setLiveUpdates(false);
        QVERIFY(!live->isChecked());
        QTest::qWait(200);
        QCOMPARE(done.size(), 0);
        QVERIFY(e.lastRun().isEmpty());
        // A slow run is cancelled by the thread control, and the window keeps answering.
        int heartbeats{0};
        QTimer timer;
        timer.setInterval(5);
        connect(&timer, &QTimer::timeout, &e, [&] { ++heartbeats; });
        timer.start();
        e.setInputContext({{"delay", 60}});
        QElapsedTimer clock;
        clock.start();
        e.start();
        QVERIFY(reaches(e, "scale", "running"));
        heartbeats = 0;
        QTest::keyClick(threads, Qt::Key_Down);
        QCOMPARE(e.executionOptions().maxThreads, 63);
        QCOMPARE(run->text(), "Cancelling…");
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QCOMPARE(e.lastRun()["phase"].toString(), "cancelled");
        QVERIFY(heartbeats > 1);
        QCOMPARE(run->text(), "Run pipeline");
        // The same options again leave a run alone. Another mode through the API cancels it.
        e.start();
        QVERIFY(reaches(e, "scale", "running"));
        e.setExecutionOptions(e.executionOptions());
        QCOMPARE(run->text(), "Cancel pipeline");
        e.setExecutionOptions({ExecutionOptions::Sequential, 63});
        QCOMPARE(run->text(), "Cancelling…");
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 2, 5000);
        QCOMPARE(e.lastRun()["phase"].toString(), "cancelled");
        QVERIFY(clock.elapsed() < 15000); // neither run waited for its one-minute step
        // With live updates off nothing runs again, and none of this is an edit or an autosave.
        QTest::qWait(200);
        QCOMPARE(done.size(), 2);
        QCOMPARE(workspaceChanges.size(), 0);
        QCOMPARE(projects.size(), 0);
        QVERIFY(!QFile::exists(file));
    }

    void parallelPythonSteps()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        o.initialWorkflowData = graphOf("pair",
                                    {node("source", "number.source", "constant", {{"value", 7}}),
                                     node("a", "number.scale", "multiply-python", {{"factor", 3}}),
                                     node("b", "number.scale", "multiply-python", {{"factor", 5}})},
                                    {wire("source", "number", "a"), wire("source", "number", "b")});
        o.execution = {ExecutionOptions::Parallel, 4};
        o.context = {{"delay", .4}};
        WorkflowWorkspaceWidget e{o};
        show(e);
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        QLabel* label{e.findChild<QLabel*>("status")};
        QVERIFY(label);
        QCOMPARE(label->text(), "Ready");
        bool together{false};
        QStringList statuses;
        connect(&e, &WorkflowWorkspaceWidget::progress, &e,
                [&](Object snap)
                {
                    together |= report(snap, "a").value("status") == "running" &&
                                report(snap, "b").value("status") == "running";
                    statuses << label->text();
                });
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 10000);
        QVERIFY(together);
        const Object run{e.lastRun()};
        QCOMPARE(run["phase"].toString(), "complete");
        QCOMPARE(run["completed"].toInt(), 3);
        QCOMPARE(run["total"].toInt(), 3);
        QCOMPARE(output(e, "a").toInt(), 21);
        QCOMPARE(output(e, "b").toInt(), 35);
        QCOMPARE(run["values"].toObject().value("b").toObject(), Object({{"number", 35}}));
        // The header counted the settled steps while both Python steps were running.
        QVERIFY(statuses.contains("Pipeline running… 1/3 steps"));
        QCOMPARE(label->text(), "Pipeline complete.");
    }

    void pythonProgress()
    {
        WorkflowWorkspaceWidget e{opts()};
        show(e);
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        QTreeWidget* tree{e.findChild<QTreeWidget*>("ganttRows")};
        QLabel* label{e.findChild<QLabel*>("status")};
        bool half{false};
        bool preview{false};
        QStringList states;
        QStringList statuses;
        connect(&e, &WorkflowWorkspaceWidget::progress, &e,
                [&](Object snap)
                {
                    Object scale{report(snap, "scale")};
                    half |= scale.value("status") == "running" && scale.value("fraction").toDouble() == .5;
                    preview |= scale.value("preview") == 7;
                    if (tree->topLevelItemCount() == 2)
                        states << tree->topLevelItem(1)->text(1);
                    statuses << label->text();
                });
        e.setInputContext({{"delay", .2}});
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QVERIFY(half);
        QVERIFY(preview);
        // The Gantt row showed each state in turn and the header counted the steps.
        QVERIFY(states.contains("waiting") && states.contains("ready") && states.contains("running"));
        QVERIFY(states.contains("running 50%"));
        QVERIFY(statuses.contains("Pipeline running… 0/2 steps"));
        QVERIFY(statuses.contains("Pipeline running… 1/2 steps"));
        QCOMPARE(label->text(), "Pipeline complete.");
        QCOMPARE(tree->topLevelItem(1)->text(1), "complete");
        QCOMPARE(report(e.lastRun(), "scale").value("fraction").toDouble(), 1.);
        QCOMPARE(output(e, "scale").toInt(), 21);
    }

    void liveUpdates()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        o.initialWorkflowData = graphOf("live",
                                    {node("source", "number.source", "constant", {{"value", 7}}),
                                     node("scale", "number.scale", "multiply-native", {{"factor", 3}})},
                                    {wire("source", "number", "scale")});
        WorkflowWorkspaceWidget e{o};
        show(e);
        QWidget* c{canvas(e)};
        QCheckBox* live{e.findChild<QCheckBox*>("liveUpdates")};
        QPushButton* run{e.findChild<QPushButton*>("run")};
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        QSignalSpy progress{&e, &WorkflowWorkspaceWidget::progress};
        QSignalSpy diagnostics{&e, &WorkflowWorkspaceWidget::diagnostic};
        const int pause{200}; // well past the 80 ms a live run waits
        // A point of the graph on the canvas, at its current pan and zoom.
        auto at{[&](QPoint world)
                {
                    auto view{e.workspace()["viewport"].toObject()};
                    return QPoint(qRound(world.x() * view["scale"].toDouble() + view["x"].toDouble()),
                                  qRound(world.y() * view["scale"].toDouble() + view["y"].toDouble()));
                }};
        const QPoint sourceCard{60, 30};
        const QPoint scaleCard{290, 30};
        QTest::mouseClick(c, Qt::LeftButton, {}, at(scaleCard));
        QCOMPARE(e.workspace()["selection"].toString(), "scale");
        // Off: edits never start a run.
        QVERIFY(!live->isChecked());
        setParam(e, "factor", "4");
        QCOMPARE(findNode(e.activeGraph(), "scale")["params"].toObject()["factor"].toInt(), 4);
        e.undo();
        e.redo();
        e.setInputContext({{"unit", "m"}});
        QTest::qWait(pause);
        QCOMPARE(done.size() + progress.size(), 0);
        QVERIFY(e.lastRun().isEmpty());
        // Switching it on runs the graph once, after the pause.
        QElapsedTimer waited;
        waited.start();
        live->click();
        QVERIFY(e.liveUpdates());
        QVERIFY(e.lastRun().isEmpty());
        QCOMPARE(run->text(), "Run pipeline");
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QVERIFY(waited.elapsed() >= 60);
        QCOMPARE(output(e, "scale").toInt(), 28);
        QTest::qWait(pause);
        QCOMPARE(done.size(), 1);
        // Switching it off and on again keeps the displayed run.
        e.setLiveUpdates(false);
        e.setLiveUpdates(true);
        QTest::qWait(pause);
        QCOMPARE(done.size(), 1);
        // One edit, one run.
        setParam(e, "factor", "5");
        QVERIFY(e.lastRun().isEmpty());
        QCOMPARE(run->text(), "Run pipeline");
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 2, 5000);
        QCOMPARE(output(e, "scale").toInt(), 35);
        QCOMPARE(e.lastRun()["graph"].toObject(), e.activeGraph());
        QTest::qWait(pause);
        QCOMPARE(done.size(), 2);
        // Three quick edits, one run for the last of them.
        for (const char* factor : {"6", "7", "8"})
            setParam(e, "factor", factor);
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 3, 5000);
        QCOMPARE(output(e, "scale").toInt(), 56);
        QTest::qWait(pause);
        QCOMPARE(done.size(), 3);
        // Panning, zooming, selecting and moving a step keep the displayed run.
        Object shown{e.lastRun()};
        QTest::keyClick(c, Qt::Key_Left);
        wheel(c, {250, 140});
        QTest::mouseClick(c, Qt::LeftButton, {}, at(sourceCard));
        QCOMPARE(e.workspace()["selection"].toString(), "source");
        auto placed{e.workspace()["positions"].toObject()};
        drag(c, at(scaleCard), at(scaleCard + QPoint(0, 80)));
        QVERIFY(e.workspace()["positions"].toObject() != placed);
        QCOMPARE(e.workspace()["selection"].toString(), "scale");
        e.undo(); // the move
        QCOMPARE(e.workspace()["positions"].toObject(), placed);
        QTest::qWait(pause);
        QCOMPARE(done.size(), 3);
        QCOMPARE(e.lastRun(), shown);
        // Undo, redo and a new input context each run again.
        e.undo();
        QVERIFY(e.lastRun().isEmpty());
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 4, 5000);
        QCOMPARE(output(e, "scale").toInt(), 49);
        e.redo();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 5, 5000);
        QCOMPARE(output(e, "scale").toInt(), 56);
        e.setInputContext({{"unit", "km"}});
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 6, 5000);
        QCOMPARE(report(e.lastRun(), "scale").value("status").toString(), "complete"); // not reused
        e.setInputContext({{"unit", "km"}}); // the same context again changes nothing
        QVERIFY(!e.lastRun().isEmpty());
        QTest::qWait(pause);
        QCOMPARE(done.size(), 6);
        // A graph that does not validate waits, without a run and without a message of its own.
        QComboBox* input{combo(e, "number input")};
        QVERIFY(input);
        input->setCurrentIndex(0);
        emit input->activated(0);
        QVERIFY(e.activeGraph()["edges"].toArray().isEmpty());
        QVERIFY(banner(e).contains("connect input"));
        int messages{static_cast<int>(diagnostics.size())};
        int snapshots{static_cast<int>(progress.size())};
        QTest::qWait(pause);
        QCOMPARE(done.size(), 6);
        QCOMPARE(progress.size(), snapshots);
        QCOMPARE(diagnostics.size(), messages);
        QVERIFY(e.lastRun().isEmpty());
        e.undo();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 7, 5000);
        QCOMPARE(output(e, "scale").toInt(), 56);
        // Opening a project and switching graphs run the graph that is shown.
        QVERIFY(e.loadDocument(twoGraphs(e.activeGraph())));
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 8, 5000);
        QCOMPARE(e.lastRun()["graph"].toObject()["id"].toString(), "live");
        QVERIFY(e.setActiveGraph("second"));
        QVERIFY(e.lastRun().isEmpty());
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 9, 5000);
        QCOMPARE(output(e, "source").toInt(), 5);
        QTest::qWait(pause);
        QCOMPARE(done.size(), 9);
        // Off again: a pending run is dropped and later edits stay quiet.
        QVERIFY(e.loadDocument(sourceGraph("second", 6)));
        live->click();
        QVERIFY(!e.liveUpdates());
        QVERIFY(e.loadDocument(sourceGraph("second", 8)));
        e.undo();
        QTest::qWait(pause);
        QCOMPARE(done.size(), 9);
        QVERIFY(e.lastRun().isEmpty());
    }

    void liveRunFollowsLatestChange()
    {
        WorkflowWorkspaceWidgetOptions o{lab()};
        o.initialWorkflowData = graphOf("held", {node("hold", "lab.hold", "only", {{"value", 1}})}, {});
        o.liveUpdates = true;
        active = peak = calls = 0;
        held = true;
        WorkflowWorkspaceWidget e{o};
        show(e);
        QCheckBox* live{e.findChild<QCheckBox*>("liveUpdates")};
        QComboBox* mode{e.findChild<QComboBox*>("executionMode")};
        QVERIFY(live->isChecked() && e.liveUpdates());
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        const int pause{200}; // well past the 80 ms a live run waits
        // The workspace widget opened with live updates on, so its graph runs by itself.
        QVERIFY(reaches(e, "hold", "running"));
        // An edit during that run replaces it. The next run is due after the pause, but it waits until
        // the step has let go of its thread.
        setParam(e, "value", "5");
        QVERIFY(e.lastRun().isEmpty());
        QTest::qWait(pause);
        QCOMPARE(calls.load(), 1);
        QCOMPARE(done.size(), 0);
        held = false;
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QCOMPARE(e.lastRun()["phase"].toString(), "complete");
        QCOMPARE(e.lastRun()["graph"].toObject(), e.activeGraph());
        QCOMPARE(output(e, "hold").toInt(), 5);
        QCOMPARE(calls.load(), 2);
        QCOMPARE(peak.load(), 1);
        QTest::qWait(pause);
        QCOMPARE(done.size(), 1);
        // Several changes during one run still end in one run, for the last of them.
        held = true;
        e.setInputContext({{"take", 2}});
        QVERIFY(reaches(e, "hold", "running"));
        setParam(e, "value", "6");
        e.setInputContext({{"take", 3}});
        setParam(e, "value", "7");
        QTest::qWait(pause);
        QCOMPARE(calls.load(), 3);
        held = false;
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 2, 5000);
        QCOMPARE(e.lastRun()["phase"].toString(), "complete");
        QCOMPARE(output(e, "hold").toInt(), 7);
        QCOMPARE(calls.load(), 4);
        QCOMPARE(peak.load(), 1);
        QTest::qWait(pause);
        QCOMPARE(done.size(), 2);
        // Another mode cancels the run that is shown, and live updates run the graph again.
        held = true;
        e.setInputContext({{"take", 4}});
        QVERIFY(reaches(e, "hold", "running"));
        mode->setCurrentIndex(1);
        QVERIFY(e.executionOptions().mode == ExecutionOptions::Parallel);
        QTest::qWait(pause);
        QCOMPARE(calls.load(), 5);
        QCOMPARE(done.size(), 2);
        held = false;
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 4, 5000);
        QCOMPARE(done[2][0].toJsonObject()["phase"].toString(), "cancelled");
        QCOMPARE(done[3][0].toJsonObject()["phase"].toString(), "complete");
        QCOMPARE(output(e, "hold").toInt(), 7);
        QCOMPARE(calls.load(), 6);
        QCOMPARE(peak.load(), 1);
        QTest::qWait(pause);
        QCOMPARE(done.size(), 4);
    }

    void manualRunWaitsForEndingJob()
    {
        WorkflowWorkspaceWidgetOptions o{lab()};
        o.initialWorkflowData = graphOf("held", {node("hold", "lab.hold", "only", {{"value", 1}})}, {});
        active = peak = calls = 0;
        held = true;
        WorkflowWorkspaceWidget e{o};
        show(e);
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        QVERIFY(!e.liveUpdates());
        // Run, edit while the step holds its thread, and Run again at once: the second run waits.
        e.start();
        QVERIFY(reaches(e, "hold", "running"));
        setParam(e, "value", "5");
        e.start();
        QTest::qWait(150);
        QCOMPARE(calls.load(), 1);
        QCOMPARE(done.size(), 0);
        held = false;
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QCOMPARE(e.lastRun()["phase"].toString(), "complete");
        QCOMPARE(e.lastRun()["graph"].toObject(), e.activeGraph());
        QCOMPARE(output(e, "hold").toInt(), 5);
        QCOMPARE(calls.load(), 2);
        QCOMPARE(peak.load(), 1);
        QTest::qWait(200);
        QCOMPARE(done.size(), 1);
        // Switching live updates off keeps a Run that is waiting.
        e.setLiveUpdates(true);
        held = true;
        setParam(e, "value", "6");
        QVERIFY(reaches(e, "hold", "running"));
        setParam(e, "value", "7");
        e.start();
        e.setLiveUpdates(false);
        QTest::qWait(150);
        QCOMPARE(calls.load(), 3);
        held = false;
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 2, 5000);
        QCOMPARE(output(e, "hold").toInt(), 7);
        QCOMPARE(calls.load(), 4);
        QCOMPARE(peak.load(), 1);
        // Cancel withdraws a Run that is waiting.
        held = true;
        setParam(e, "value", "8");
        e.start();
        QVERIFY(reaches(e, "hold", "running"));
        setParam(e, "value", "9");
        e.start();
        e.cancel();
        held = false;
        QTest::qWait(250);
        QCOMPARE(done.size(), 2);
        QCOMPARE(calls.load(), 5);
        QCOMPARE(peak.load(), 1);
        QVERIFY(e.lastRun().isEmpty());
    }

    void queuedManualRunStaysWithItsGraph_data()
    {
        QTest::addColumn<QString>("replacement");
        QTest::newRow("switch") << QString{"switch"};
        QTest::newRow("project-reusing-id") << QString{"project"};
        QTest::newRow("load-graph") << QString{"graph"};
        QTest::newRow("preset-reusing-id") << QString{"preset"};
        QTest::newRow("same-graph-edit") << QString{"edit"};
    }

    void queuedManualRunStaysWithItsGraph()
    {
        QFETCH(QString, replacement);
        WorkflowWorkspaceWidgetOptions o{lab()};
        o.initialWorkflowData = twoGraphs(graphOf("held", {node("hold", "lab.hold", "only", {{"value", 1}})}, {}));
        o.initialWorkflowData = withViewValue(o.initialWorkflowData, "extension", "saved");
        Object preset{sourceGraph("held", 5)};
        preset["extension"] = "preset";
        o.presets.insert("Five", preset);
        active = peak = calls = 0;
        held = true;
        WorkflowWorkspaceWidget e{o};
        show(e);
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(active.load(), 1, 5000);
        setParam(e, "value", "5");
        e.start();
        if (replacement == "switch")
            QVERIFY(e.setActiveGraph("second"));
        else if (replacement == "project")
            QVERIFY(e.loadDocument(twoGraphs(sourceGraph("held", 5))));
        else if (replacement == "preset")
        {
            QAction* action{entry(e.findChild<QMenu*>("workflowMenu"), "Five")};
            QVERIFY(action);
            action->trigger();
            QCOMPARE(e.activeGraph(), preset);
            QCOMPARE(viewValue(e.project(), "extension").toString(), "saved");
        }
        else if (replacement == "edit")
            setParam(e, "value", "6");
        else
            QVERIFY(e.loadDocument(sourceGraph("loaded", 5)));
        held = false;
        if (replacement == "edit")
        {
            QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
            QCOMPARE(output(e, "hold").toInt(), 6);
            return;
        }
        QTRY_COMPARE_WITH_TIMEOUT(active.load(), 0, 5000);
        QTest::qWait(200);
        QCOMPARE(done.size(), 0);
        QVERIFY(e.lastRun().isEmpty());
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QCOMPARE(output(e, "source").toInt(), 5);
    }

    void cancelStaysCancelledWithLiveUpdates()
    {
        WorkflowWorkspaceWidgetOptions o{lab()};
        o.initialWorkflowData = graphOf("held", {node("hold", "lab.hold", "only", {{"value", 1}})}, {});
        o.liveUpdates = true;
        active = peak = calls = 0;
        held = true;
        WorkflowWorkspaceWidget e{o};
        show(e);
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        QPushButton* run{e.findChild<QPushButton*>("run")};
        QVERIFY(reaches(e, "hold", "running"));
        QCOMPARE(run->text(), "Cancel pipeline");
        run->click();
        QCOMPARE(run->text(), "Cancelling…");
        held = false;
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QCOMPARE(e.lastRun()["phase"].toString(), "cancelled");
        // Nothing changed, so nothing runs again.
        QTest::qWait(250);
        QCOMPARE(done.size(), 1);
        QCOMPARE(calls.load(), 1);
        QCOMPARE(e.lastRun()["phase"].toString(), "cancelled");
        QCOMPARE(run->text(), "Run pipeline");
        // The next change does.
        setParam(e, "value", "5");
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 2, 5000);
        QCOMPARE(e.lastRun()["phase"].toString(), "complete");
        QCOMPARE(output(e, "hold").toInt(), 5);
        QCOMPARE(calls.load(), 2);
    }

    void viewerFollowsSelectionAndDisplaysConnectedInputs()
    {
        WorkflowWorkspaceWidgetOptions options{opts()};
        auto viewer{new demo::ImageViewerWidget};
        options.viewer = viewer;
        WorkflowWorkspaceWidget workspaceWidget{options};
        viewer->attach(workspaceWidget);
        show(workspaceWidget);
        auto* value{viewer->findChild<QLabel*>("resultValue")};
        auto* viewedPort{viewer->findChild<QLabel*>("viewedPort")};
        QVERIFY(value && viewedPort);

        QSignalSpy finished{&workspaceWidget, &WorkflowWorkspaceWidget::finished};
        workspaceWidget.start();
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 10000);
        const QJsonValue runId{workspaceWidget.lastRun().value("id")};
        QCOMPARE(value->text(), "21");
        QVERIFY(viewedPort->text().contains("Output"));
        chooseViewerPort(workspaceWidget, {228, 35}, "Outputs", "number", true);

        QTest::mouseClick(canvas(workspaceWidget), Qt::LeftButton, {}, QPoint{45, 35});
        QCOMPARE(workspaceWidget.workspace().value("selection").toString(), "source");
        QCOMPARE(value->text(), "7");
        chooseViewerPort(workspaceWidget, {228, 35}, "Inputs", "number");
        QCOMPARE(workspaceWidget.workspace().value("selection").toString(), "scale");
        QVERIFY(viewedPort->text().contains("Input"));
        QCOMPARE(value->text(), "7");

        QTest::mouseClick(canvas(workspaceWidget), Qt::LeftButton, {}, QPoint{45, 35});
        QTest::mouseClick(canvas(workspaceWidget), Qt::LeftButton, {}, QPoint{228, 35});
        QVERIFY(viewedPort->text().contains("Output"));
        QCOMPARE(value->text(), "21");
        QCOMPARE(workspaceWidget.lastRun().value("id"), runId);
        QCOMPARE(finished.size(), 1);

        Object workspace{workspaceWidget.workspace()};
        Object graph{workspace.value("graph").toObject()};
        graph["edges"] = Array{};
        workspace["graph"] = graph;
        QVERIFY(workspaceWidget.loadDocument(workspace));
        chooseViewerPort(workspaceWidget, {228, 35}, "Inputs", "number");
        QVERIFY(value->text().contains("connect", Qt::CaseInsensitive));
    }

    void staleViewerClearsOnReloadContextAndRerun()
    {
        WorkflowWorkspaceWidgetOptions options{opts()};
        auto viewer{new demo::ImageViewerWidget};
        options.viewer = viewer;
        WorkflowWorkspaceWidget workspaceWidget{options};
        viewer->attach(workspaceWidget);
        show(workspaceWidget);
        auto* value{viewer->findChild<QLabel*>("resultValue")};
        auto* gantt{workspaceWidget.findChild<QTreeWidget*>("ganttRows")};
        QVERIFY(value && gantt);
        QSignalSpy finished{&workspaceWidget, &WorkflowWorkspaceWidget::finished};
        QSignalSpy cleared{&workspaceWidget, &WorkflowWorkspaceWidget::lastRunInvalidated};
        QSignalSpy projects{&workspaceWidget, &WorkflowWorkspaceWidget::projectChanged};
        QSignalSpy workspaces{&workspaceWidget, &WorkflowWorkspaceWidget::workspaceChanged};
        const auto checkCleared{[&](int count)
                                {
                                    QCOMPARE(cleared.size(), count);
                                    QVERIFY(workspaceWidget.lastRun().isEmpty());
                                    QCOMPARE(value->text(), "Run the pipeline to view its output");
                                    QCOMPARE(gantt->topLevelItemCount(), 0);
                                }};
        workspaceWidget.start();
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 10000);
        QCOMPARE(value->text(), "21");
        QVERIFY(workspaceWidget.loadDocument(workspaceWidget.project()));
        checkCleared(1);
        QCOMPARE(projects.size(), 0);
        QCOMPARE(workspaces.size(), 0);
        QVERIFY(workspaceWidget.loadDocument(workspaceWidget.workspace()));
        checkCleared(1);

        workspaceWidget.start();
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 2, 10000);
        QCOMPARE(value->text(), "21");
        workspaceWidget.setInputContext({{"revision", 2}});
        checkCleared(2);
        workspaceWidget.setInputContext({{"revision", 2}});
        checkCleared(2);
        workspaceWidget.start();
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 3, 10000);
        QCOMPARE(value->text(), "21");
        workspaceWidget.start();
        checkCleared(3);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 4, 10000);
        QCOMPARE(value->text(), "21");

        {
            const QSignalBlocker blocked{workspaceWidget};
            QVERIFY(workspaceWidget.loadDocument(workspaceWidget.project()));
            QVERIFY(workspaceWidget.lastRun().isEmpty());
            QCOMPARE(value->text(), "Run the pipeline to view its output");
            QCOMPARE(gantt->topLevelItemCount(), 0);
            QCOMPARE(cleared.size(), 3);
        }
        QCOMPARE(projects.size(), 0);
        QCOMPARE(workspaces.size(), 0);
    }

    void hostCanReactToRunInvalidation_data()
    {
        QTest::addColumn<bool>("destroy");
        QTest::newRow("restart") << false;
        QTest::newRow("delete") << true;
    }

    void hostCanReactToRunInvalidation()
    {
        QFETCH(bool, destroy);
        WorkflowWorkspaceWidgetOptions options{opts()};
        options.initialWorkflowData = sourceGraph("number", 7);
        auto workspaceWidget{std::make_unique<WorkflowWorkspaceWidget>(options)};
        show(*workspaceWidget);
        QSignalSpy finished{workspaceWidget.get(), &WorkflowWorkspaceWidget::finished};
        workspaceWidget->start();
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 5000);
        int invalidations{0};
        connect(
            workspaceWidget.get(), &WorkflowWorkspaceWidget::lastRunInvalidated, this,
            [&]
            {
                ++invalidations;
                QVERIFY(workspaceWidget->lastRun().isEmpty());
                if (destroy)
                    workspaceWidget.reset();
                else
                    workspaceWidget->start();
            },
            Qt::DirectConnection);
        const Object project{workspaceWidget->project()};
        QVERIFY(workspaceWidget->loadDocument(project));
        QCOMPARE(invalidations, 1);
        if (destroy)
            QVERIFY(!workspaceWidget);
        else
        {
            QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 2, 5000);
            QCOMPARE(output(*workspaceWidget, "source").toInt(), 7);
            QCOMPARE(invalidations, 1);
        }
    }

    void invalidationReceiversSeeEmptyRunBeforeReplacementStarts_data()
    {
        QTest::addColumn<QString>("trigger");
        QTest::newRow("rerun") << QString{"rerun"};
        QTest::newRow("reload-and-start") << QString{"reload"};
        QTest::newRow("context-and-start") << QString{"context"};
        QTest::newRow("reload-and-live-timeout") << QString{"live"};
        QTest::newRow("supersede-unstarted-rerun") << QString{"supersede"};
    }

    void invalidationReceiversSeeEmptyRunBeforeReplacementStarts()
    {
        QFETCH(QString, trigger);
        WorkflowWorkspaceWidgetOptions options{opts()};
        options.initialWorkflowData = sourceGraph("number", 7);
        WorkflowWorkspaceWidget workspaceWidget{options};
        show(workspaceWidget);
        QSignalSpy finished{&workspaceWidget, &WorkflowWorkspaceWidget::finished};
        QSignalSpy progress{&workspaceWidget, &WorkflowWorkspaceWidget::progress};
        workspaceWidget.start();
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 5000);
        progress.clear();
        int observations{0};
        connect(
            &workspaceWidget, &WorkflowWorkspaceWidget::lastRunInvalidated, this,
            [&]
            {
                if (trigger == "supersede")
                    QVERIFY(workspaceWidget.loadDocument(sourceGraph("replacement", 9)));
                if (trigger == "reload" || trigger == "context" || trigger == "supersede")
                    workspaceWidget.start();
                QEventLoop nested;
                connect(&workspaceWidget, &WorkflowWorkspaceWidget::finished, &nested, &QEventLoop::quit);
                QTimer::singleShot(220, &nested, &QEventLoop::quit);
                nested.exec();
            },
            Qt::DirectConnection);
        connect(
            &workspaceWidget, &WorkflowWorkspaceWidget::lastRunInvalidated, this,
            [&]
            {
                ++observations;
                QVERIFY(workspaceWidget.lastRun().isEmpty());
                QCOMPARE(finished.size(), 1);
                QCOMPARE(progress.size(), 0);
            },
            Qt::DirectConnection);

        if (trigger == "live")
            workspaceWidget.setLiveUpdates(true);
        if (trigger == "reload" || trigger == "live")
            QVERIFY(workspaceWidget.loadDocument(workspaceWidget.project()));
        else if (trigger == "context")
            workspaceWidget.setInputContext({{"revision", 2}});
        else
            workspaceWidget.start();

        QCOMPARE(observations, 1);
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 2, 5000);
        QCOMPARE(output(workspaceWidget, "source").toInt(), trigger == "supersede" ? 9 : 7);
        QCOMPARE(activeGraph(workspaceWidget.project()), trigger == "supersede" ? "replacement" : "number");
        QCOMPARE(observations, 1);
    }

    void cancelWithdrawsQueuedLiveIntent_data()
    {
        QTest::addColumn<bool>("matured");
        QTest::newRow("before-live-timeout") << false;
        QTest::newRow("after-live-timeout") << true;
    }

    void cancelWithdrawsQueuedLiveIntent()
    {
        QFETCH(bool, matured);
        WorkflowWorkspaceWidgetOptions options{lab()};
        options.initialWorkflowData = graphOf("held", {node("hold", "lab.hold", "only", {{"value", 1}})}, {});
        active = peak = calls = 0;
        held = false;
        WorkflowWorkspaceWidget workspaceWidget{options};
        const auto release{qScopeGuard([&] { held = false; })};
        show(workspaceWidget);
        QSignalSpy finished{&workspaceWidget, &WorkflowWorkspaceWidget::finished};
        workspaceWidget.setLiveUpdates(true);
        workspaceWidget.cancel();
        QTest::qWait(250);
        QVERIFY(workspaceWidget.liveUpdates());
        QCOMPARE(calls.load(), 0);
        QVERIFY(workspaceWidget.lastRun().isEmpty());

        held = true;
        setParam(workspaceWidget, "value", "2");
        QTRY_COMPARE_WITH_TIMEOUT(active.load(), 1, 5000);
        setParam(workspaceWidget, "value", "3");
        workspaceWidget.start(); // a manual request now awaits the older job
        if (matured)
            QTest::qWait(180); // the live request is also ready
        workspaceWidget.cancel();
        held = false;
        QTRY_COMPARE_WITH_TIMEOUT(active.load(), 0, 5000);
        QTest::qWait(250);
        QCOMPARE(calls.load(), 1);
        QCOMPARE(peak.load(), 1);
        QCOMPARE(finished.size(), 0);
        QVERIFY(workspaceWidget.lastRun().isEmpty());
        QVERIFY(workspaceWidget.liveUpdates());

        setParam(workspaceWidget, "value", "4");
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 5000);
        QCOMPARE(output(workspaceWidget, "hold").toInt(), 4);
        QCOMPARE(calls.load(), 2);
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

    void removingInactiveGraphsKeepsTheActiveRunAndDraft()
    {
        const QString file{profile()};
        WorkflowWorkspaceWidgetOptions options{lab()};
        options.autosaveFile = file;
        options.initialWorkflowData =
            twoGraphs(graphOf("held", {node("hold", "lab.hold", "only", {{"value", 7}})}, {}));
        auto graphs{options.initialWorkflowData["graphs"].toArray()};
        graphs.append(sourceGraph("third", 11));
        options.initialWorkflowData["graphs"] = graphs;
        WorkflowWorkspaceWidget workspaceWidget{std::move(options)};
        show(workspaceWidget);
        const auto release{qScopeGuard([&] { held = false; })};
        held = true;
        calls = 0;
        QSignalSpy finished{&workspaceWidget, &WorkflowWorkspaceWidget::finished};
        workspaceWidget.start();
        QTRY_COMPARE_WITH_TIMEOUT(calls.load(), 1, 5000);
        QVERIFY(reaches(workspaceWidget, "hold", "running"));
        const QString runId{workspaceWidget.lastRun()["id"].toString()};
        const Object activeView{workspaceWidget.workspace()};
        auto field{workspaceWidget.findChild<QLineEdit*>("param-value")};
        QVERIFY(field);
        field->setFocus();
        field->setText("39");
        field->setModified(true);
        QSignalSpy projects{&workspaceWidget, &WorkflowWorkspaceWidget::projectChanged};
        QSignalSpy views{&workspaceWidget, &WorkflowWorkspaceWidget::workspaceChanged};

        QVERIFY(workspaceWidget.removeGraph("second"));
        QCOMPARE(workspaceWidget.workspace(), activeView);
        QCOMPARE(workspaceWidget.lastRun()["id"].toString(), runId);
        QCOMPARE(report(workspaceWidget.lastRun(), "hold")["status"].toString(), "running");
        QCOMPARE(workspaceWidget.findChild<QLineEdit*>("param-value"), field);
        QVERIFY(field->hasFocus() && field->isModified());
        QCOMPARE(field->text(), "39");
        QCOMPARE(listedGraphs(workspaceWidget), QStringList({"held", "third"}));
        QCOMPARE(checkedGraph(workspaceWidget), "held");
        QCOMPARE(projects.size(), 1);
        QCOMPARE(views.size(), 0);

        held = false;
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 5000);
        QCOMPARE(output(workspaceWidget, "hold").toInt(), 7);
        const Object run{workspaceWidget.lastRun()};
        QVERIFY(workspaceWidget.removeGraph("third"));
        QCOMPARE(workspaceWidget.lastRun(), run);
        QCOMPARE(workspaceWidget.workspace(), activeView);
        QCOMPARE(listedGraphs(workspaceWidget), QStringList{"held"});
        QCOMPARE(checkedGraph(workspaceWidget), "held");
        QCOMPARE(graphIds(readFile(file)), QStringList{"held"});
        QCOMPARE(projects.size(), 2);
        QCOMPARE(views.size(), 0);
        QCOMPARE(calls.load(), 1);
    }

    void removingInactiveGraphKeepsTheRunFailureDiagnostic()
    {
        WorkflowWorkspaceWidgetOptions options{lab()};
        options.initialWorkflowData = twoGraphs(graphOf("failing", {node("flaky", "lab.flaky", "only")}, {}));
        WorkflowWorkspaceWidget workspaceWidget{std::move(options)};
        show(workspaceWidget);
        QSignalSpy finished{&workspaceWidget, &WorkflowWorkspaceWidget::finished};
        workspaceWidget.start();
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 5000);
        const Object failed{workspaceWidget.lastRun()};
        const QString issue{banner(workspaceWidget)};
        QCOMPARE(failed["phase"].toString(), "failed");
        QVERIFY(issue.contains("deliberate native failure"));

        QSignalSpy diagnostics{&workspaceWidget, &WorkflowWorkspaceWidget::diagnostic};
        QVERIFY(workspaceWidget.removeGraph("second"));
        QCOMPARE(workspaceWidget.lastRun(), failed);
        QCOMPARE(banner(workspaceWidget), issue);
        QCOMPARE(diagnostics.size(), 0);
    }

    void hostCanDeleteWorkspaceWidgetDuringPublication_data()
    {
        QTest::addColumn<QString>("signal");
        QTest::newRow("project") << QString{"project"};
        QTest::newRow("workspace") << QString{"workspace"};
        QTest::newRow("selection") << QString{"selection"};
        QTest::newRow("use-mode") << QString{"use-mode"};
        QTest::newRow("validation") << QString{"validation"};
        QTest::newRow("save") << QString{"save"};
    }

    void hostCanDeleteWorkspaceWidgetDuringPublication()
    {
        QFETCH(QString, signal);
        const QString path{profile()};
        auto e{std::make_unique<WorkflowWorkspaceWidget>(opts(path))};
        QVERIFY(e->loadDocument(twoGraphs(e->activeGraph())));
        const auto closeWorkspaceWidget{[&] { e.reset(); }};
        if (signal == "project")
            connect(e.get(), &WorkflowWorkspaceWidget::projectChanged, this, closeWorkspaceWidget, Qt::DirectConnection);
        else if (signal == "workspace")
            connect(e.get(), &WorkflowWorkspaceWidget::workspaceChanged, this, closeWorkspaceWidget, Qt::DirectConnection);
        else if (signal == "selection")
            connect(e.get(), &WorkflowWorkspaceWidget::selectionChanged, this, closeWorkspaceWidget, Qt::DirectConnection);
        else if (signal == "use-mode")
            connect(e.get(), &WorkflowWorkspaceWidget::useModeChanged, this, closeWorkspaceWidget, Qt::DirectConnection);
        else
            connect(e.get(), &WorkflowWorkspaceWidget::diagnostic, this, closeWorkspaceWidget, Qt::DirectConnection);
        // The host calls the public API directly, outside any event dispatched to a widget.
        if (signal == "validation")
        {
            Object invalid{e->activeGraph()};
            invalid["edges"] = Array{};
            QVERIFY(e->loadDocument(invalid));
        }
        else if (signal == "use-mode")
            e->setUseMode(true);
        else
        {
            if (signal == "save")
                QVERIFY(QFile::remove(path));
            QVERIFY(e->setActiveGraph("second"));
        }
        QVERIFY(!e);
    }

    void hostCanDeleteWorkspaceWidgetDuringCanvasInteraction_data()
    {
        QTest::addColumn<QString>("interaction");
        QTest::newRow("click") << QString{"click"};
        QTest::newRow("keyboard-select") << QString{"keyboard-select"};
        QTest::newRow("delete") << QString{"delete"};
        QTest::newRow("move") << QString{"move"};
        QTest::newRow("wire") << QString{"wire"};
        QTest::newRow("invalid-drop") << QString{"invalid-drop"};
    }

    void hostCanDeleteWorkspaceWidgetDuringCanvasInteraction()
    {
        QFETCH(QString, interaction);
        WorkflowWorkspaceWidgetOptions options{opts()};
        if (interaction == "wire")
        {
            auto graph{options.initialWorkflowData["graph"].toObject()};
            graph["edges"] = Array{};
            options.initialWorkflowData["graph"] = graph;
        }
        auto workspaceWidget{std::make_unique<WorkflowWorkspaceWidget>(std::move(options))};
        show(*workspaceWidget);
        QWidget* graphCanvas{canvas(*workspaceWidget)};
        const auto closeWorkspaceWidget{[&] { workspaceWidget.reset(); }};
        if (interaction == "click" || interaction == "keyboard-select")
            connect(workspaceWidget.get(), &WorkflowWorkspaceWidget::selectionChanged, this, closeWorkspaceWidget, Qt::DirectConnection);
        else if (interaction == "invalid-drop")
            connect(workspaceWidget.get(), &WorkflowWorkspaceWidget::diagnostic, this, closeWorkspaceWidget, Qt::DirectConnection);
        else
            connect(workspaceWidget.get(), &WorkflowWorkspaceWidget::workspaceChanged, this, closeWorkspaceWidget, Qt::DirectConnection);

        const auto mouse{[graphCanvas](QEvent::Type type, QPointF point, Qt::MouseButtons buttons)
                         {
                             QMouseEvent event{type,           point,   graphCanvas->mapToGlobal(point.toPoint()),
                                               Qt::LeftButton, buttons, Qt::NoModifier};
                             QCoreApplication::sendEvent(graphCanvas, &event);
                         }};
        if (interaction == "click")
            mouse(QEvent::MouseButtonPress, {45, 37}, Qt::LeftButton);
        else if (interaction == "keyboard-select" || interaction == "delete")
        {
            if (interaction == "keyboard-select")
                QTest::keyClick(graphCanvas, Qt::Key_Tab);
            QKeyEvent event{QEvent::KeyPress, interaction == "delete" ? Qt::Key_Delete : Qt::Key_Space, Qt::NoModifier};
            QCoreApplication::sendEvent(graphCanvas, &event);
        }
        else
        {
            const QPointF source{interaction == "move" ? QPointF{210, 37} : QPointF{161, 71}};
            const QPointF target{interaction == "wire" ? QPointF{190, 71} : QPointF{115, 145}};
            mouse(QEvent::MouseButtonPress, source, Qt::LeftButton);
            QVERIFY(workspaceWidget);
            mouse(QEvent::MouseButtonRelease, target, Qt::NoButton);
        }
        QVERIFY(!workspaceWidget);
    }

    void hostCanDeleteWorkspaceWidgetDuringComponentDialog_data()
    {
        QTest::addColumn<bool>("valid");
        QTest::newRow("accepted") << true;
        QTest::newRow("refused") << false;
    }

    void hostCanDeleteWorkspaceWidgetDuringComponentDialog()
    {
        QFETCH(bool, valid);
        auto workspaceWidget{std::make_unique<WorkflowWorkspaceWidget>(opts())};
        show(*workspaceWidget);
        componentAction(*workspaceWidget, "Create component…")->trigger();
        QPointer<QDialog> dialog{componentDialog(*workspaceWidget)};
        QVERIFY(dialog && dialog->isVisible());
        const auto closeWorkspaceWidget{[&] { workspaceWidget.reset(); }};
        if (valid)
        {
            dialog->findChild<QLineEdit*>("componentTitle")->setText("Scale tool");
            connect(workspaceWidget.get(), &WorkflowWorkspaceWidget::workspaceChanged, this, closeWorkspaceWidget, Qt::DirectConnection);
        }
        else
            connect(workspaceWidget.get(), &WorkflowWorkspaceWidget::diagnostic, this, closeWorkspaceWidget, Qt::DirectConnection);
        QVERIFY(QMetaObject::invokeMethod(dialog->findChild<QDialogButtonBox*>(), "accepted", Qt::DirectConnection));
        QVERIFY(!workspaceWidget);
        QVERIFY(!dialog);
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

    void hostCanDeleteWorkspaceWidgetDuringRunNotification_data()
    {
        QTest::addColumn<bool>("duringProgress");
        QTest::newRow("progress") << true;
        QTest::newRow("finished") << false;
    }

    void hostCanDeleteWorkspaceWidgetDuringRunNotification()
    {
        QFETCH(bool, duringProgress);
        WorkflowWorkspaceWidgetOptions options{opts()};
        options.initialWorkflowData = sourceGraph("run", 7);
        auto workspaceWidget{std::make_unique<WorkflowWorkspaceWidget>(std::move(options))};
        const auto closeWorkspaceWidget{[&] { workspaceWidget.reset(); }};
        if (duringProgress)
            connect(workspaceWidget.get(), &WorkflowWorkspaceWidget::progress, this, closeWorkspaceWidget, Qt::DirectConnection);
        else
            connect(workspaceWidget.get(), &WorkflowWorkspaceWidget::finished, this, closeWorkspaceWidget, Qt::DirectConnection);
        workspaceWidget->start();
        QTRY_VERIFY_WITH_TIMEOUT(!workspaceWidget, 5000);
    }

    void failureDiagnosticCanSupersedeTheRun()
    {
        WorkflowWorkspaceWidgetOptions o{lab()};
        o.initialWorkflowData = graphOf("failure", {node("bad", "lab.flaky", "only")}, {});
        WorkflowWorkspaceWidget e{o};
        show(e);
        QSignalSpy finished{&e, &WorkflowWorkspaceWidget::finished};
        QString failure;
        const QMetaObject::Connection replaceContext{connect(
            &e, &WorkflowWorkspaceWidget::diagnostic, &e,
            [&](const QString& message)
            {
                if (!message.contains("deliberate native failure"))
                    return;
                failure = message;
                e.setInputContext({{"revision", 2}});
            },
            Qt::DirectConnection)};

        e.start();
        QTRY_VERIFY_WITH_TIMEOUT(!failure.isEmpty(), 5000);
        QVERIFY(e.lastRun().isEmpty());
        QCOMPARE(finished.size(), 0);
        QCOMPARE(e.findChild<QPushButton*>("run")->text(), "Run pipeline");

        disconnect(replaceContext);
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 5000);
        QCOMPARE(e.lastRun()["phase"].toString(), "failed");
        QCOMPARE(finished.first().first().toJsonObject(), e.lastRun());
    }

    void supersededRunKeepsItsCache()
    {
        WorkflowWorkspaceWidgetOptions o{lab()};
        // The slow consumer comes first so that it is the selected step.
        o.initialWorkflowData = graphOf(
            "kept",
            {node("slow", "lab.slow", "only", {{"factor", 3}}), node("tally", "lab.tally", "only", {{"value", 7}})},
            {wire("tally", "number", "slow")});
        o.liveUpdates = true;
        tallies = 0;
        held = true;
        WorkflowWorkspaceWidget e{o};
        show(e);
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        QVERIFY(reaches(e, "slow", "running"));
        QCOMPARE(tallies.load(), 1);
        // The edit replaces the run. What its first step produced is used again.
        setParam(e, "factor", "4");
        held = false;
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QCOMPARE(e.lastRun()["phase"].toString(), "complete");
        QCOMPARE(output(e, "slow").toInt(), 28);
        QCOMPARE(report(e.lastRun(), "tally").value("status").toString(), "reused");
        QCOMPARE(tallies.load(), 1);
    }

    void workspaceWidgetPlanUsesCurrentRunSettingsAndGraph()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        Object source{ref("context.source")};
        source["title"] = "Context source";
        source["output"] = Object{{"port", "number"}, {"schema", "number@1"}};
        Object algorithm{ref("offset")};
        algorithm["title"] = "Add offset";
        algorithm["parameters"] = Object{{"value", Object{{"default", 7}}}};
        algorithm["execution"] = Object{{"reentrant", true}, {"threadLimit", 4}};
        std::atomic_int budget{0};
        std::atomic_int starts{0};
        const auto offset{[&](const Invocation& c)
                          {
                              budget = c.threads;
                              ++starts;
                              if (c.context.value("wait").toBool())
                              {
                                  QElapsedTimer waited;
                                  waited.start();
                                  while (!c.cancelled() && waited.elapsed() < 10000)
                                      QThread::msleep(2);
                              }
                              return c.params.value("value").toInt() + c.context.value("offset").toInt();
                          }};
        o.registry.add({source, {{algorithm, offset}}});
        o.initialWorkflowData = twoGraphs(graphOf("first", {node("source", "context.source", "offset")}, {}));
        WorkflowWorkspaceWidget e{o};
        show(e);
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        const auto run{[&](int expected)
                       {
                           const qsizetype count{done.size()};
                           e.start();
                           QTRY_COMPARE_WITH_TIMEOUT(done.size(), count + 1, 5000);
                           QCOMPARE(e.lastRun()["phase"].toString(), "complete");
                           QCOMPARE(e.lastRun()["graph"].toObject(), e.activeGraph());
                           QCOMPARE(output(e, "source").toInt(), expected);
                       }};
        run(7);
        QCOMPARE(budget.load(), 1);
        QTest::keyClick(canvas(e), Qt::Key_Left);
        run(7);
        QCOMPARE(report(e.lastRun(), "source")["status"].toString(), "reused");
        QCOMPARE(starts.load(), 1);

        // The plan can stay, but a new context requires a fresh invocation with this run's budget.
        e.setExecutionOptions({ExecutionOptions::Parallel, 3});
        e.setInputContext({{"offset", 5}});
        run(12);
        QCOMPARE(starts.load(), 2);
        QCOMPARE(budget.load(), 3);
        setParam(e, "value", "8");
        run(13);
        QCOMPARE(starts.load(), 3);

        // Switch while the worker still owns the old graph's plan. Both graphs use the same node ID.
        e.setInputContext({{"wait", true}});
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(starts.load(), 4, 5000);
        QVERIFY(e.setActiveGraph("second"));
        run(5);
        QCOMPARE(done.size(), 5);
        QVERIFY(e.setActiveGraph("first"));
        e.setInputContext({{"offset", 5}});
        run(13);
        QCOMPARE(report(e.lastRun(), "source")["status"].toString(), "reused");
        QCOMPARE(starts.load(), 4);
    }

    void cancelledRunKeepsSettledCacheEntries()
    {
        WorkflowWorkspaceWidgetOptions o{lab()};
        o.initialWorkflowData = graphOf(
            "kept",
            {node("tally", "lab.tally", "only", {{"value", 7}}), node("slow", "lab.slow", "only", {{"factor", 3}})},
            {wire("tally", "number", "slow")});
        tallies = 0;
        held = true;
        WorkflowWorkspaceWidget e{o};
        show(e);
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        e.start();
        QVERIFY(reaches(e, "slow", "running"));
        e.cancel();
        held = false;
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QCOMPARE(e.lastRun()["phase"].toString(), "cancelled");
        QCOMPARE(report(e.lastRun(), "tally")["status"].toString(), "complete");
        QCOMPARE(report(e.lastRun(), "slow")["status"].toString(), "cancelled");

        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 2, 5000);
        QCOMPARE(e.lastRun()["phase"].toString(), "complete");
        QCOMPARE(report(e.lastRun(), "tally")["status"].toString(), "reused");
        QCOMPARE(report(e.lastRun(), "slow")["status"].toString(), "complete");
        QCOMPARE(output(e, "slow").toInt(), 21);
        QCOMPARE(tallies.load(), 1);
    }

    void workspaceWidgetCacheRetainsRunnerEvictions()
    {
        constexpr int batchSize{64};
        constexpr int batches{5};
        const auto source{[](int value) {
            return node(QString("source-%1").arg(value), "number.source", "constant", {{"value", value}});
        }};
        Array nodes;
        for (int value{0}; value < batchSize; ++value)
            nodes.append(source(value));
        const Object graph{graphOf("cache", nodes, {})};
        WorkflowWorkspaceWidgetOptions o{opts()};
        o.initialWorkflowData = graph;

        // Find the lowest key across five batches without duplicating Flow's cache key calculation.
        // Save its batch for last so the new entry sorts lower than all 256 retained entries.
        QMap<QByteArray, QPair<int, int>> firstKeys;
        const std::atomic_bool stop{false};
        for (int batch{0}; batch < batches; ++batch)
        {
            Cache cache;
            QCOMPARE(execute(graph, o.registry, {{"batch", batch}}, stop, {}, &cache)["phase"].toString(), "complete");
            QCOMPARE(cache.size(), batchSize);
            firstKeys.insert(cache.firstKey(), {batch, cache.first().toInt()});
        }
        QCOMPARE(firstKeys.size(), batches);
        auto lowest{firstKeys.cbegin()};
        const QPair<int, int> added{lowest.value()};
        const QPair<int, int> evicted{(++lowest).value()};

        WorkflowWorkspaceWidget e{o};
        show(e);
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        const auto run{[&](int batch)
                       {
                           e.setInputContext({{"batch", batch}});
                           e.start();
                           return done.wait(5000) && e.lastRun()["phase"] == "complete";
                       }};
        for (int batch{0}; batch < batches; ++batch)
            if (batch != added.first)
                QVERIFY(run(batch));

        const Object incoming{source(added.second)};
        const QString incomingId{incoming["id"].toString()};
        QVERIFY(e.loadDocument(graphOf("cache", {incoming}, {})));
        QVERIFY(run(added.first));
        QCOMPARE(report(e.lastRun(), incomingId)["status"].toString(), "complete");
        QVERIFY(run(added.first));
        QCOMPARE(report(e.lastRun(), incomingId)["status"].toString(), "reused");

        const Object removed{source(evicted.second)};
        QVERIFY(e.loadDocument(graphOf("cache", {removed}, {})));
        QVERIFY(run(evicted.first));
        QCOMPARE(report(e.lastRun(), removed["id"].toString())["status"].toString(), "complete");
    }

    void destructionIsQuiet()
    {
        // A thread count that was typed but not entered is committed when the window hides.
        {
            WorkflowWorkspaceWidgetOptions o{opts()};
            o.execution = {ExecutionOptions::Parallel, 4};
            auto e{new WorkflowWorkspaceWidget(o)};
            show(*e);
            openSettings(*e);
            QSpinBox* threads{e->findChild<QSpinBox*>("threadCount")};
            threads->setFocus();
            threads->selectAll();
            QTest::keyClicks(threads, "12");
            QCOMPARE(e->executionOptions().maxThreads, 4);
            delete e;
            QCoreApplication::processEvents();
        }
        // A live run that was still waiting for its pause never starts.
        {
            WorkflowWorkspaceWidgetOptions o{lab()};
            o.initialWorkflowData = graphOf("held", {node("hold", "lab.hold", "only", {{"value", 1}})}, {});
            o.liveUpdates = true;
            active = peak = calls = 0;
            held = false;
            auto e{new WorkflowWorkspaceWidget(o)};
            show(*e);
            delete e;
            QTest::qWait(150);
            QCOMPARE(calls.load(), 0);
        }
        // A replaced run in flight and pending manual and live requests all end with the workspace widget.
        {
            WorkflowWorkspaceWidgetOptions o{lab()};
            o.initialWorkflowData = graphOf("held", {node("hold", "lab.hold", "only", {{"value", 1}})}, {});
            o.liveUpdates = true;
            active = peak = calls = 0;
            held = true;
            auto e{new WorkflowWorkspaceWidget(o)};
            show(*e);
            QVERIFY(reaches(*e, "hold", "running"));
            QSignalSpy finished{e, &WorkflowWorkspaceWidget::finished};
            setParam(*e, "value", "5");
            e->start();
            QVERIFY(e->lastRun().isEmpty());
            // The destructor waits for the step, which another thread lets go.
            std::thread release{[this]
                                {
                                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                                    held = false;
                                }};
            delete e;
            release.join();
            QTest::qWait(150);
            QCOMPARE(calls.load(), 1);
            QCOMPARE(active.load(), 0);
            QCOMPARE(finished.size(), 0);
        }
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

    void failureSkipsConsumer()
    {
        WorkflowWorkspaceWidgetOptions o{lab()};
        o.initialWorkflowData = graphOf("branches",
                                    {node("source", "number.source", "constant", {{"value", 7}}),
                                     node("other", "number.scale", "multiply-native", {{"factor", 3}}),
                                     node("bad", "lab.flaky", "only"),
                                     node("after", "number.scale", "multiply-native", {{"factor", 3}})},
                                    {wire("source", "number", "other"), wire("bad", "number", "after")});
        WorkflowWorkspaceWidget e{o};
        show(e);
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        QTreeWidget* tree{e.findChild<QTreeWidget*>("ganttRows")};
        for (const ExecutionOptions& options : {ExecutionOptions{}, ExecutionOptions{ExecutionOptions::Parallel, 4}})
        {
            e.setExecutionOptions(options);
            e.setInputContext({{"mode", int(options.mode)}}); // a new context, so nothing is reused
            e.start();
            QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1 + int(options.mode), 5000);
            const Object run{e.lastRun()};
            QCOMPARE(run["phase"].toString(), "failed");
            QCOMPARE(report(run, "bad").value("status").toString(), "failed");
            QCOMPARE(report(run, "after").value("status").toString(), "skipped");
            QCOMPARE(report(run, "after").value("reason").toString(), "Upstream step failed.");
            QCOMPARE(report(run, "other").value("status").toString(), "complete");
            QCOMPARE(output(e, "other").toInt(), 21);
            QVERIFY(output(e, "after").isUndefined());
            QCOMPARE(run["completed"].toInt(), 2);
            QVERIFY(banner(e).contains("deliberate native failure"));
            // The Gantt names both states and explains them where the pointer rests.
            QCOMPARE(tree->topLevelItemCount(), 4);
            QCOMPARE(tree->topLevelItem(2)->text(1), "failed");
            QVERIFY(tree->topLevelItem(2)->toolTip(1).contains("deliberate native failure"));
            QCOMPARE(tree->topLevelItem(3)->text(1), "skipped");
            QVERIFY(tree->topLevelItem(3)->toolTip(1).contains("Upstream step failed."));
            QVERIFY(tree->topLevelItem(1)->toolTip(1).isEmpty());
        }
        // The cards are 226 apart at 75% zoom. The line under each is red for the failure, grey for the
        // skipped step and green for the branch that completed.
        auto line{[](int index) { return QPoint(qRound(8 + .75 * (16 + 226 * index + 94)), 85); }};
        auto failed{[](QColor c) { return c.red() > 200 && c.green() < 175 && c.blue() < 155; }};
        auto muted{[](QColor c) {
            return c.red() > 95 && c.red() < 135 && c.green() > c.red() && c.blue() > c.green() &&
                   c.blue() - c.red() < 45;
        }};
        auto settled{[](QColor c) { return c.green() > 180 && c.green() - c.red() > 50 && c.blue() < 200; }};
        QWidget* c{canvas(e)};
        setDarkCanvasPalette(c);
        QVERIFY(painted(c, line(1), settled) && !painted(c, line(1), failed) && !painted(c, line(1), muted));
        QVERIFY(painted(c, line(2), failed) && !painted(c, line(2), muted));
        QVERIFY(painted(c, line(3), muted) && !painted(c, line(3), failed) && !painted(c, line(3), settled));

        QPalette lightPalette{c->palette()};
        lightPalette.setColor(QPalette::Window, Qt::white);
        lightPalette.setColor(QPalette::Base, Qt::white);
        c->setPalette(lightPalette);
        QVERIFY(
            painted(c, line(1), [](QColor color) { return color.green() < 150 && color.green() - color.red() > 30; }));
        QVERIFY(
            painted(c, line(2), [](QColor color) { return color.red() < 190 && color.red() - color.green() > 50; }));
        // The inspector gives the reason for the selected step.
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, tree->visualItemRect(tree->topLevelItem(3)).center());
        QCOMPARE(e.workspace()["selection"].toString(), "after");
        QVERIFY(shows(e, "skipped\nUpstream step failed."));
    }

    void severalOutputs()
    {
        WorkflowWorkspaceWidgetOptions o{lab()};
        Object positions{{"source", Object{{"x", 20}, {"y", 20}}},
                         {"split", Object{{"x", 240}, {"y", 20}}},
                         {"lo", Object{{"x", 480}, {"y", 20}}},
                         {"hi", Object{{"x", 480}, {"y", 160}}}};
        Object graph{
            graphOf("fan",
                    {node("source", "number.source", "constant", {{"value", 7}}), node("split", "lab.split", "only"),
                     node("lo", "number.scale", "multiply-native", {{"factor", 3}}),
                     node("hi", "number.scale", "multiply-native", {{"factor", 3}})},
                    {wire("source", "number", "split")})};
        o.initialWorkflowData = Object{{"workspaceVersion", 1},
                                   {"graph", graph},
                                   {"positions", positions},
                                   {"selection", "source"},
                                   {"viewport", Object{{"x", 0}, {"y", 0}, {"scale", 1}}}};
        WorkflowWorkspaceWidget e{o};
        show(e);
        QWidget* c{canvas(e)};
        setDarkCanvasPalette(c);
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        QPushButton* run{e.findChild<QPushButton*>("run")};
        QVERIFY(!run->isEnabled()); // two inputs are still open
        // At 100% zoom a card is 188 wide. Its first port row is 58.5 below its top, the next 21 lower.
        // The split card lists its outputs by name: high, then low.
        const QPoint high{425, 78};
        const QPoint low{425, 99};
        const QPoint loInput{483, 78};
        const QPoint hiInput{483, 218};
        const QPoint lowWire{441, 99};
        auto wired{[&](QString port, QString to)
                   { return e.activeGraph()["edges"].toArray().contains(wire("split", port, to)); }};
        QVERIFY(!wirePainted(c, lowWire));
        // The pointer drags the upper port to one consumer.
        drag(c, high, hiInput);
        QVERIFY(wired("high", "hi"));
        QCOMPARE(e.activeGraph()["edges"].toArray().size(), 2);
        // The keyboard takes the lower port to the other: six parts in is split.low, two more is lo.number.
        for (int i{0}; i < 6; ++i)
            QTest::keyClick(c, Qt::Key_Tab);
        QTest::keyClick(c, Qt::Key_Space);
        QVERIFY(banner(e).contains("Choose a compatible input."));
        QTest::keyClick(c, Qt::Key_Tab);
        QTest::keyClick(c, Qt::Key_Tab);
        QTest::keyClick(c, Qt::Key_Return);
        QVERIFY(wired("low", "lo"));
        QCOMPARE(e.activeGraph()["edges"].toArray().size(), 3);
        QCOMPARE(e.workspace()["selection"].toString(), "lo");
        QVERIFY(wirePainted(c, lowWire)); // the wire leaves the lower port
        QVERIFY(run->isEnabled());
        // Each wire is one undoable edit. Clicking the lower port and then the input connects them again.
        Object complete{e.activeGraph()};
        e.undo();
        QVERIFY(!wired("low", "lo") && wired("high", "hi"));
        QVERIFY(!wirePainted(c, lowWire));
        QTest::mouseClick(c, Qt::LeftButton, {}, low);
        QTest::mouseClick(c, Qt::LeftButton, {}, loInput);
        QCOMPARE(e.activeGraph(), complete);
        // The whole card selects its step, the second port row included.
        QTest::mouseClick(c, Qt::LeftButton, {}, QPoint(300, 112));
        QCOMPARE(e.workspace()["selection"].toString(), "split");
        // The run delivers both values, each to its consumer.
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QCOMPARE(e.lastRun()["phase"].toString(), "complete");
        QCOMPARE(e.lastRun()["values"].toObject()["split"].toObject(), Object({{"high", 8}, {"low", 6}}));
        QCOMPARE(output(e, "split").toInt(), 8);
        QCOMPARE(output(e, "hi").toInt(), 24);
        QCOMPARE(output(e, "lo").toInt(), 18);
        // The inspector lists each port of the selected step, and one value for a single output.
        QVERIFY(shows(e, "complete\nhigh · 8\nlow · 6"));
        QTest::mouseClick(c, Qt::LeftButton, {}, QPoint(500, 30));
        QCOMPARE(e.workspace()["selection"].toString(), "lo");
        QVERIFY(shows(e, "complete · 18"));
        // Its source chooser offers both ports of the split step by name.
        QComboBox* input{combo(e, "number input")};
        QVERIFY(input);
        QCOMPARE(items(input),
                 QStringList({"Disconnected", "source.number", "split · high", "split · low", "hi.number"}));
        QCOMPARE(input->currentText(), "split · low");
        int other{input->findText("split · high")};
        input->setCurrentIndex(other);
        emit input->activated(other);
        QVERIFY(wired("high", "lo") && wired("high", "hi") && !wired("low", "lo"));
        QVERIFY(e.lastRun().isEmpty());
        e.undo();
        QCOMPARE(e.activeGraph(), complete);
        input = combo(e, "number input");
        QVERIFY(input);
        QCOMPARE(input->currentText(), "split · low");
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
        QCOMPARE(stepTypeOf(o.registry, instance)["inputs"].toObject(), Object({{"number", "number@1"}}));
        QCOMPARE(outputsOf(stepTypeOf(o.registry, instance)), Object({{"result", "number@1"}}));
        QCOMPARE(algorithmOf(o.registry, instance)["parameters"].toObject().keys(), QStringList{"first-factor"});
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
        // The inspector names the component, has no algorithm to choose, and lists the exposed
        // controls with the values the instance uses.
        QLabel* heading{e.findChild<QLabel*>("inspectorTitle")};
        QVERIFY(heading && heading->isVisible());
        QCOMPARE(heading->text(), QString::fromUtf8("Scale twice – Component"));
        QVERIFY(!combo(e, "Algorithm"));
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
        // Removing a component from the library is confirmed. Instances keep their own copy.
        QCOMPARE(library(e), QStringList({"scale-twice@1", "scale-twice@2", "scale-twice@3"}));
        QAction* gone{libraryAction(e, "componentRemove", "Scale twice more (scale-twice v2)")};
        QVERIFY(gone);
        before = e.project();
        answer(QMessageBox::Cancel);
        gone->trigger();
        QCOMPARE(e.project(), before);
        gone = libraryAction(e, "componentRemove", "Scale twice more (scale-twice v2)");
        QVERIFY(gone);
        answer(QMessageBox::Yes);
        gone->trigger();
        QCOMPARE(library(e), QStringList({"scale-twice@1", "scale-twice@3"}));
        QVERIFY(!libraryAction(e, "componentRemove", "Scale twice more (scale-twice v2)"));
        QCOMPARE(findNode(e.activeGraph(), "tool")["component"].toObject(), v2);
        QCOMPARE(e.activeGraph(), workspaceOf(before, "component-demo")["graph"].toObject());
        QVERIFY(!e.removeComponent("scale-twice", 2));
        QVERIFY(banner(e).contains("no component scale-twice version 2"));
        QVERIFY(e.removeComponent("scale-twice", 3));
        QVERIFY(e.removeComponent("scale-twice", 1));
        QVERIFY(library(e).isEmpty());
        QVERIFY(libraryAction(e, "componentInsert", "No components in this project"));
        QVERIFY(!libraryAction(e, "componentInsert", "No components in this project")->isEnabled());
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 10000);
        QCOMPARE(output(e, "tool").toInt(), 70);
    }

    void componentUpdateIsMonotonic()
    {
        WorkflowWorkspaceWidgetOptions options{opts()};
        Object project{readFile(example("component.project.json"))};
        auto graphs{project["graphs"].toArray()};
        auto graph{graphs.first().toObject()};
        auto nodes{graph["nodes"].toArray()};
        const auto tool{nodes[1].toObject()};
        auto held{tool["component"].toObject()};
        const qint64 version{9'007'199'254'740'992};
        held["version"] = version;
        nodes[1] = instanceNode(held, "tool", tool["params"].toObject());
        graph["nodes"] = nodes;
        graphs[0] = graph;
        project["graphs"] = graphs;
        options.initialWorkflowData = project;
        WorkflowWorkspaceWidget workspaceWidget{options};
        show(workspaceWidget);
        auto* update{componentAction(workspaceWidget, "Update selected from library")};
        QVERIFY(update && !update->isEnabled()); // The library has only v1.
        QCOMPARE(workspaceWidget.workspace()["selection"].toString(), "tool");

        Object alternate{held};
        alternate["title"] = "Different definition at the same version";
        QVERIFY(workspaceWidget.addComponent(alternate));
        QVERIFY(!update->isEnabled());
        QCOMPARE(workspaceWidget.activeGraph(), graph);

        Object incompatible{held};
        incompatible["version"] = version + 1;
        auto inputs{incompatible["inputs"].toArray()};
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

        QVERIFY(workspaceWidget.removeComponentVersion("scale-twice", version));
        QVERIFY(update->isEnabled()); // The adjacent version is still in the library.
        QVERIFY(!workspaceWidget.removeComponentVersion("scale-twice", version));
        QVERIFY(workspaceWidget.removeComponentVersion("scale-twice", version + 1));
        QVERIFY(!update->isEnabled());
        QVERIFY(workspaceWidget.removeComponent("scale-twice", 1));
        QVERIFY(workspaceWidget.project()["components"].toArray().isEmpty());
        QCOMPARE(workspaceWidget.activeGraph(), graph);
        workspaceWidget.undo();
        QCOMPARE(workspaceWidget.activeGraph(), graph);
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
        QCOMPARE(confirmationFormat, Qt::PlainText);
        QCOMPARE(library(e), QStringList({"scale-twice@1", "scale-twice@2147483648"}));
        QCOMPARE(e.activeGraph(), updated);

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
        // So is the definition the selected instance holds, which need not be in the library.
        QCOMPARE(e.insertComponent(extended), QStringList{"kept"});
        QVERIFY(e.removeComponent("kept", 1));
        QAction* held{libraryAction(e, "componentExport", "Selected instance")};
        QVERIFY(held && held->isEnabled());
        QString embedded{tmp.filePath("embedded.component.json")};
        chooseFile(embedded);
        held->trigger();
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
        QCOMPARE(disk, saved);
        WorkflowWorkspaceWidget reopened{opts()};
        show(reopened);
        QVERIFY(reopened.loadDocument(readFile(path)));
        QCOMPARE(reopened.project(), saved);
        QVERIFY(libraryAction(reopened, "componentInsert", "Scale twice (kept v1)"));
        QCOMPARE(findNode(reopened.activeGraph(), "kept")["component"].toObject(), extended);
    }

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
        QApplication::setActiveWindow(workspaceWidget.get());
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
        Object stepType{ref("lab.stream-split")};
        stepType["title"] = "Streaming pair";
        stepType["inputs"] = Object{};
        stepType["outputs"] = Object{{"low", "number@1"}, {"high", "number@1"}};
        Object algorithm{ref("only")};
        algorithm["parameters"] = Object{};
        o.registry.add({stepType,
                        {{algorithm,
                          [this](const Invocation& c) -> QJsonValue
                          {
                              c.publish(Object{{"low", 6}, {"high", 8}});
                              c.progress(.5);
                              while (held && !c.cancelled())
                                  QThread::msleep(2);
                              return Object{{"low", 5}, {"high", 9}};
                          }}}});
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

    void useModeDraftLifetime()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        const Object first{readProject(readFile(example("component.project.json")))};
        auto second{workspaceOf(first).value("graph").toObject()};
        second["id"] = "second";
        auto nodes{second["nodes"].toArray()};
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
        QVERIFY(!e.loadDocument(Object{{"projectVersion", 2}}));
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

    void graphsAddedAndRemoved()
    {
        QString file{profile()};
        WorkflowWorkspaceWidget e{opts(file)};
        show(e);
        QPushButton* graphMenu{e.findChild<QPushButton*>("graphButton")};
        QPushButton* menu{e.findChild<QPushButton*>("graphButton")};
        QVERIFY(graphMenu && graphMenu->isVisible());
        QVERIFY(menu && menu->isVisible() && menu->menu());
        QVERIFY(!menu->accessibleName().isEmpty() && (menu->focusPolicy() & Qt::TabFocus));
        QAction* fresh{entry(menu->menu(), "New graph…")};
        QAction* drop{entry(menu->menu(), "Remove graph")};
        QVERIFY(fresh && drop);
        QVERIFY(!drop->isEnabled()); // a project keeps at least one graph
        QPushButton* undo{button(e, "Undo")};
        const Object first{e.activeGraph()};
        QSignalSpy projects{&e, &WorkflowWorkspaceWidget::projectChanged};
        QSignalSpy workspaceChanges{&e, &WorkflowWorkspaceWidget::workspaceChanged};
        QSignalSpy selections{&e, &WorkflowWorkspaceWidget::selectionChanged};
        QSignalSpy diagnostics{&e, &WorkflowWorkspaceWidget::diagnostic};
        // A prompt that is cancelled adds nothing.
        enterText("second", false);
        fresh->trigger();
        QCOMPARE(graphIds(e.project()), QStringList{"number-scale"});
        QCOMPARE(projects.size(), 0);
        // The new graph has one step that runs as it is, becomes the active graph and is saved.
        enterText("second");
        fresh->trigger();
        QCOMPARE(graphIds(e.project()), QStringList({"number-scale", "second"}));
        QCOMPARE(activeGraph(e.project()), "second");
        QCOMPARE(listedGraphs(e), QStringList({"number-scale", "second"}));
        QCOMPARE(checkedGraph(e), "second");
        QCOMPARE(nodeIds(e.activeGraph()), QStringList{"number-source"});
        QCOMPARE(e.workspace()["selection"].toString(), "number-source");
        QCOMPARE(workspaceOf(e.project()), e.workspace());
        QVERIFY(banner(e).isEmpty());
        QVERIFY(e.findChild<QPushButton*>("run")->isEnabled());
        QCOMPARE(projects.size(), 1);
        QCOMPARE(workspaceChanges.size(), 1);
        QCOMPARE(selections.size(), 1);
        QCOMPARE(graphIds(readProject(readFile(file), false)), QStringList({"number-scale", "second"}));
        QCOMPARE(activeGraph(readProject(readFile(file), false)), "second");
        QVERIFY(drop->isEnabled());
        // Each graph has its own history.
        QVERIFY(!undo->isEnabled());
        setParam(e, "value", "9");
        QVERIFY(undo->isEnabled());
        chooseGraph(e, "number-scale");
        QCOMPARE(e.activeGraph(), first);
        QVERIFY(!undo->isEnabled());
        QTest::keyClick(canvas(e), Qt::Key_Delete);
        Object edited{e.activeGraph()};
        QCOMPARE(edited["nodes"].toArray().size(), 1);
        QVERIFY(e.setActiveGraph("second"));
        e.undo();
        QCOMPARE(findNode(e.activeGraph(), "number-source")["params"].toObject()["value"].toInt(), 7);
        QVERIFY(!undo->isEnabled());
        // The API adds a graph the same way and refuses a used ID or a broken graph.
        QVERIFY(e.addGraph(sourceGraph("third", 3)));
        QCOMPARE(activeGraph(e.project()), "third");
        QCOMPARE(e.activeGraph(), sourceGraph("third", 3));
        QVERIFY(!undo->isEnabled());
        Object before{e.project()};
        int messages{static_cast<int>(diagnostics.size())};
        int changes{static_cast<int>(projects.size())};
        QVERIFY(!e.addGraph(sourceGraph("second", 1)));
        QVERIFY(banner(e).contains("already has a graph with the ID second"));
        QVERIFY(!e.addGraph(Object{{"schemaVersion", 2}, {"id", "empty"}}));
        enterText("not an id");
        fresh->trigger();
        QVERIFY(banner(e).contains("valid ID"));
        QCOMPARE(diagnostics.size(), messages + 3);
        QCOMPARE(e.project(), before);
        QCOMPARE(projects.size(), changes);
        // Adding a graph leaves the run of the graph that was shown.
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QCOMPARE(output(e, "source").toInt(), 3);
        QVERIFY(e.addGraph(sourceGraph("fourth", 4)));
        QVERIFY(e.lastRun().isEmpty());
        QCOMPARE(graphIds(e.project()), QStringList({"number-scale", "second", "third", "fourth"}));
        // Remove graph asks first. It removes the active graph and shows the first one, with the
        // history that graph had.
        before = e.project();
        answer(QMessageBox::Cancel);
        drop->trigger();
        QCOMPARE(e.project(), before);
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 2, 5000);
        answer(QMessageBox::Yes);
        drop->trigger();
        QCOMPARE(graphIds(e.project()), QStringList({"number-scale", "second", "third"}));
        QCOMPARE(activeGraph(e.project()), "number-scale");
        QCOMPARE(checkedGraph(e), "number-scale");
        QCOMPARE(e.activeGraph(), edited);
        QVERIFY(e.lastRun().isEmpty());
        QVERIFY(undo->isEnabled());
        QVERIFY(!e.project()["workspace"].toObject()["graphs"].toObject().contains("fourth"));
        QCOMPARE(graphIds(readProject(readFile(file), false)), QStringList({"number-scale", "second", "third"}));
        // Another graph is removed without leaving the active one. Its history goes with it.
        QVERIFY(e.setActiveGraph("second"));
        setParam(e, "value", "9");
        QVERIFY(e.setActiveGraph("number-scale"));
        workspaceChanges.clear();
        changes = projects.size();
        QVERIFY(e.removeGraph("second"));
        QCOMPARE(graphIds(e.project()), QStringList({"number-scale", "third"}));
        QCOMPARE(e.activeGraph(), edited);
        QCOMPARE(projects.size(), changes + 1);
        QCOMPARE(workspaceChanges.size(), 0);
        QVERIFY(e.addGraph(sourceGraph("second", 2)));
        QVERIFY(!undo->isEnabled());
        QVERIFY(e.setActiveGraph("number-scale"));
        e.undo();
        QCOMPARE(e.activeGraph(), first);
        // An unknown graph and the last graph stay.
        QVERIFY(!e.removeGraph("missing"));
        QVERIFY(banner(e).contains("no graph missing"));
        QVERIFY(e.removeGraph("second"));
        QVERIFY(e.removeGraph("third"));
        before = e.project();
        QVERIFY(!e.removeGraph("number-scale"));
        QVERIFY(banner(e).contains("at least one graph"));
        QCOMPARE(e.project(), before);
        QVERIFY(!drop->isEnabled());
        QCOMPARE(listedGraphs(e), QStringList{"number-scale"});
        WorkflowWorkspaceWidget reopened{opts(file)};
        show(reopened);
        QCOMPARE(reopened.project(), before);
    }

    // The desktop Viewer shows a pending status, the decoded output, or the reason decoding failed.
    void imageViewerShowsRunImage()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        Object stepType{ref("test.image")};
        stepType["title"] = "Test image";
        stepType["inputs"] = Object{};
        stepType["outputs"] = Object{{"alternate", "image@1"}, {"image", "image@1"}};
        Object algorithm{ref("fill")};
        algorithm["title"] = "Fill";
        algorithm["parameters"] = Object{{"broken", Object{{"default", false}}}};
        QImage pixels{6, 4, QImage::Format_RGB32};
        pixels.fill(QColor(255, 128, 0));
        const Object png{demo::imageValue(pixels)};
        QImage alternatePixels{3, 2, QImage::Format_RGB32};
        alternatePixels.fill(Qt::blue);
        const Object alternate{demo::imageValue(alternatePixels)};
        Object broken{png};
        broken["data"] = "AAAA";
        auto fill{[png, alternate, broken](const Invocation& call) -> QJsonValue {
            return Object{{"alternate", alternate}, {"image", call.params.value("broken").toBool() ? broken : png}};
        }};
        o.registry.add({stepType, {{algorithm, fill}}});
        Object workspace{o.initialWorkflowData};
        workspace["graph"] = graphOf("picture", {node("picture", "test.image", "fill")}, {});
        workspace["positions"] = Object{{"picture", Object{{"x", 16}, {"y", 20}}}};
        workspace["selection"] = "picture";
        o.initialWorkflowData = workspace;
        auto viewer{new demo::ImageViewerWidget};
        o.viewer = viewer;
        WorkflowWorkspaceWidget e{o};
        viewer->attach(e);
        show(e);
        QCOMPARE(viewer->parentWidget() != nullptr, true); // the workspace widget owns the Viewer
        demo::ImagePreviewWidget* preview{
            dynamic_cast<demo::ImagePreviewWidget*>(viewer->findChild<QLabel*>("imagePreview"))};
        QVERIFY(preview && preview->isVisible());
        QCOMPARE(preview->accessibleName(), "Image preview");
        QCOMPARE(preview->text(), "Run the pipeline to view its output");
        QVERIFY(preview->imageSize().isEmpty());

        QSignalSpy finished{&e, &WorkflowWorkspaceWidget::finished};
        e.start();
        QTRY_COMPARE(finished.size(), 1);
        QTRY_COMPARE(preview->imageSize(), QSize(3, 2)); // The first declared output is alternate.
        chooseViewerPort(e, {45, 35}, "Outputs", "image");
        QTRY_COMPARE(preview->imageSize(), QSize(6, 4));
        QVERIFY(preview->text().isEmpty());
        QLabel* details{viewer->findChild<QLabel*>("imageDetails")};
        QCOMPARE(details->text(), QString("6 %1 4 pixels").arg(QChar(0x00D7)));
        QCOMPARE(preview->accessibleDescription(), details->text());
        QVERIFY(painted(preview, preview->rect().center(),
                        [](QColor color) { return color.red() > 240 && qAbs(color.green() - 128) < 8; }));

        chooseViewerPort(e, {45, 35}, "Outputs", "alternate");
        // The watcher delivers its result once the event loop runs. Until then the prior image must be hidden.
        QCOMPARE(preview->text(), "Decoding image…");
        QCOMPARE(preview->accessibleDescription(), preview->text());
        QVERIFY(preview->imageSize().isEmpty());
        QVERIFY(!details->isVisible());
        QTRY_COMPARE(preview->imageSize(), QSize(3, 2));
        chooseViewerPort(e, {45, 35}, "Outputs", "image");
        QTRY_COMPARE(preview->imageSize(), QSize(6, 4));

        // A new run retains the chosen port and clears the previous run's value.
        e.start();
        QTRY_COMPARE(finished.size(), 2);
        QCOMPARE(preview->imageSize(), QSize(6, 4));

        Object failing{findNode(e.activeGraph(), "picture")};
        failing["params"] = Object{{"broken", true}};
        Object graph{e.activeGraph()};
        graph["nodes"] = Array{failing};
        QVERIFY(e.loadDocument(graph));
        QVERIFY(preview->imageSize().isEmpty()); // the edit invalidated the shown run
        chooseViewerPort(e, {45, 35}, "Outputs", "image");
        e.start();
        QTRY_COMPARE(finished.size(), 3);
        QTRY_COMPARE(preview->text(), "Invalid PNG data or image dimensions.");
        QVERIFY(preview->imageSize().isEmpty());
        QVERIFY(!details->isVisible());

        // Equal replacement also cancels a decode that has not yet been delivered.
        chooseViewerPort(e, {45, 35}, "Outputs", "alternate");
        QCOMPARE(preview->text(), "Decoding image…");
        QVERIFY(e.loadDocument(e.project()));
        QVERIFY(e.lastRun().isEmpty());
        QCOMPARE(preview->text(), "Run the pipeline to view its output");
        QTest::qWait(100);
        QCOMPARE(preview->text(), "Run the pipeline to view its output");
        QVERIFY(preview->imageSize().isEmpty());
        QVERIFY(!details->isVisible());
    }

    // The preview fits its image into the label, keeping its shape, and falls back to the label's text without one.
    void imagePreviewPaintsImage()
    {
        demo::ImagePreviewWidget preview{"No image"};
        preview.resize(120, 60);
        QImage pixels{2, 2, QImage::Format_RGB32};
        pixels.fill(QColor(0, 200, 255));
        preview.setImage(pixels);
        QCOMPARE(preview.imageSize(), QSize(2, 2));
        QVERIFY(painted(&preview, {60, 30}, [](QColor color) { return color.blue() > 240 && color.red() < 16; }));
        QVERIFY(!painted(&preview, {8, 30}, [](QColor color) { return color.blue() > 240 && color.red() < 16; }));
        preview.setImage({});
        QVERIFY(preview.imageSize().isEmpty());
        QCOMPARE(preview.text(), "No image");
    }

    // The standalone app reads --use and an optional file. Recovery data goes to SMARTFLOW_TEST_DATA_DIR
    // when it is set and to the app data folder otherwise; there is no --profile option.
    void desktopCommandLine()
    {
        const QByteArray savedDirectory{qgetenv("SMARTFLOW_TEST_DATA_DIR")};
        const bool hadDirectory{qEnvironmentVariableIsSet("SMARTFLOW_TEST_DATA_DIR")};
        // Restore the variable even when a check below fails and returns early.
        const std::shared_ptr<void> restore{nullptr, [&](void*)
                                            {
                                                if (hadDirectory)
                                                    qputenv("SMARTFLOW_TEST_DATA_DIR", savedDirectory);
                                                else
                                                    qunsetenv("SMARTFLOW_TEST_DATA_DIR");
                                            }};
        QCommandLineParser parser;
        desktop::addDesktopOptions(parser);
        QVERIFY(parser.parse({"smartflow-sandbox", "--use", "flow.project.json"}));
        qputenv("SMARTFLOW_TEST_DATA_DIR", tmp.path().toUtf8());
        desktop::DesktopOptions options{desktop::desktopOptions(parser)};
        QCOMPARE(options.file, "flow.project.json");
        QVERIFY(options.useMode);
        QCOMPARE(options.autosaveFile, tmp.path() + "/workspace.json");
        QCOMPARE(options.windowSize, QSize(1080, 720));

        qunsetenv("SMARTFLOW_TEST_DATA_DIR");
        QCommandLineParser plain;
        desktop::addDesktopOptions(plain);
        QVERIFY(plain.parse({"smartflow-sandbox"}));
        options = desktop::desktopOptions(plain);
        QVERIFY(options.file.isEmpty());
        QVERIFY(!options.useMode);
        QCOMPARE(options.autosaveFile,
                 QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/workspace.json");

        QCommandLineParser removed;
        desktop::addDesktopOptions(removed);
        QVERIFY(!removed.parse({"smartflow-sandbox", "--profile", "elsewhere"}));
        QVERIFY(removed.errorText().contains("profile"));
    }
};
QTEST_MAIN(WorkspaceTests)
#include "workspace.moc"
