#include "support.h"
#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <smartflow/pythonOperation.h>
#include <smartflow/workspaceData.h>
#include <QtWidgets>
#include <QScopeGuard>
#include <stdexcept>

using namespace smartflow;

QString WorkspaceTest::profile() const
{
    return tmp.filePath(QUuid::createUuid().toString() + ".json");
}

WorkflowWorkspaceWidgetOptions WorkspaceTest::opts(QString path)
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
    o.registry.add(
        {def("number.scale", "Scale number", {{"number", "number@1"}}),
         {{py, pythonOperation(PYTHON, root + "/python/smartflow/worker.py", root + "/tests/slow_step.py", "scale")},
          {cpp, [](const Invocation& c)
           { return c.inputs.value("number").toDouble() * c.params.value("factor").toDouble(); }}}});
    return o;
}

void WorkspaceTest::show(WorkflowWorkspaceWidget& e)
{
    e.resize(1440, 940);
    e.show();
    QCoreApplication::processEvents();
}

QWidget* WorkspaceTest::canvas(WorkflowWorkspaceWidget& e)
{
    return e.findChild<QWidget*>("canvas");
}

QString WorkspaceTest::banner(WorkflowWorkspaceWidget& e)
{
    return e.findChild<QLabel*>("banner")->text();
}

QPushButton* WorkspaceTest::button(WorkflowWorkspaceWidget& e, QString text)
{
    for (QPushButton* b : e.findChildren<QPushButton*>())
        if (b->text() == text)
            return b;
    return nullptr;
}

Object WorkspaceTest::sourceGraph(QString id, int value)
{
    Object node{{"id", "source"},
                {"stepType", ref("number.source")},
                {"algorithm", ref("constant")},
                {"params", Object{{"value", value}}}};
    return {{"schemaVersion", 2}, {"id", id}, {"nodes", Array{node}}, {"edges", Array{}}};
}

// The given graph, then a native one-node graph with the ID "second". Each has its last node selected.
Object WorkspaceTest::twoGraphs(Object first)
{
    Object views{{first["id"].toString(), Object{{"selection", first["nodes"].toArray().last().toObject()["id"]}}},
                 {"second", Object{{"selection", "source"}}}};
    return {{"projectVersion", 1},
            {"id", "pair"},
            {"graphs", Array{first, sourceGraph("second", 5)}},
            {"components", Array{}},
            {"workspace", Object{{"graphs", views}}}};
}

void WorkspaceTest::drag(QWidget* c, QPoint a, QPoint b, bool cancel)
{
    QTest::mousePress(c, Qt::LeftButton, {}, a);
    QTest::mouseMove(c, b);
    if (cancel)
        QTest::keyClick(c, Qt::Key_Escape);
    QTest::mouseRelease(c, Qt::LeftButton, {}, b);
}

// opts() plus a step that fails, a step with two outputs, a source that counts its calls, a consumer
// that waits while `held` is set, and a step that keeps its thread while `held` is set without
// checking for cancellation, counting its calls and how many of them overlap.
WorkflowWorkspaceWidgetOptions WorkspaceTest::lab()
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

Object WorkspaceTest::node(QString id, QString stepType, QString algorithm, Object params)
{
    return {{"id", id}, {"stepType", ref(stepType)}, {"algorithm", ref(algorithm)}, {"params", params}};
}

Object WorkspaceTest::wire(QString from, QString output, QString to)
{
    return {{"from", endpoint(from, output)}, {"to", endpoint(to, "number")}};
}

Object WorkspaceTest::graphOf(QString id, Array nodes, Array edges)
{
    return {{"schemaVersion", 2}, {"id", id}, {"nodes", nodes}, {"edges", edges}};
}

Object WorkspaceTest::placed(Array nodes, Array edges, QMap<QString, QPointF> cards)
{
    Object positions;
    for (auto card{cards.cbegin()}; card != cards.cend(); ++card)
        positions[card.key()] = Object{{"x", card->x()}, {"y", card->y()}};
    return {{"workspaceVersion", 1},
            {"graph", graphOf("placed", nodes, edges)},
            {"positions", positions},
            {"viewport", Object{{"x", 0}, {"y", 0}, {"scale", 1}}}};
}

Object WorkspaceTest::report(const Object& run, QString id)
{
    return run.value("nodes").toObject().value(id).toObject();
}

QJsonValue WorkspaceTest::output(WorkflowWorkspaceWidget& e, QString id)
{
    return e.lastRun().value("outputs").toObject().value(id);
}

// Waits, with the event loop running, until the displayed run reports this status for the step.
bool WorkspaceTest::reaches(WorkflowWorkspaceWidget& e, QString id, QString status, int timeout)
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
void WorkspaceTest::setParam(WorkflowWorkspaceWidget& e, QString name, QString text)
{
    QLineEdit* field{e.findChild<QScrollArea*>()->widget()->findChild<QLineEdit*>("param-" + name)};
    QVERIFY(field);
    field->setFocus();
    field->selectAll();
    QTest::keyClicks(field, text);
    QTest::keyClick(field, Qt::Key_Return);
}

QStringList WorkspaceTest::items(QComboBox* box)
{
    QStringList texts;
    for (int i{0}; i < box->count(); ++i)
        texts << box->itemText(i);
    return texts;
}

QComboBox* WorkspaceTest::combo(WorkflowWorkspaceWidget& e, QString label)
{
    for (QComboBox* box : e.findChildren<QComboBox*>())
        if (box->isVisible() && box->accessibleName() == label)
            return box;
    return nullptr;
}

bool WorkspaceTest::shows(WorkflowWorkspaceWidget& e, QString text)
{
    for (QLabel* l : e.findChildren<QLabel*>())
        if (l->isVisible() && l->text().contains(text))
            return true;
    return false;
}

// Whether a pixel within two pixels of the point passes the test.
bool WorkspaceTest::painted(QWidget* c, QPoint at, std::function<bool(QColor)> test)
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

void WorkspaceTest::setDarkCanvasPalette(QWidget* canvas)
{
    QPalette palette{canvas->palette()};
    palette.setColor(QPalette::Window, Qt::black);
    palette.setColor(QPalette::WindowText, Qt::cyan);
    palette.setColor(QPalette::Base, Qt::black);
    palette.setColor(QPalette::Highlight, Qt::cyan);
    canvas->setPalette(palette);
}

bool WorkspaceTest::wirePainted(QWidget* canvas, QPoint at)
{
    return painted(canvas, at,
                   [](QColor color) { return color.green() - color.red() > 110 && color.blue() - color.red() > 110; });
}

void WorkspaceTest::wheel(QWidget* c, QPoint pt, QPoint distance)
{
    QWheelEvent event{pt, c->mapToGlobal(pt), QPoint(), distance, Qt::NoButton, {}, Qt::NoScrollPhase, false};
    QApplication::sendEvent(c, &event);
}

// Component and graph helpers.
QString WorkspaceTest::example(QString name)
{
    return QDir::cleanPath(QString(FIXTURES) + "/../../examples/" + name);
}

// source 7 -> a (x3) -> b (x2) -> sink (x1), all native: 42.
Object WorkspaceTest::chain()
{
    return graphOf("chain",
                   {node("source", "number.source", "constant", {{"value", 7}}),
                    node("a", "number.scale", "multiply-native", {{"factor", 3}}),
                    node("b", "number.scale", "multiply-native", {{"factor", 2}}),
                    node("sink", "number.scale", "multiply-native", {{"factor", 1}})},
                   {wire("source", "number", "a"), wire("a", "number", "b"), wire("b", "number", "sink")});
}

QStringList WorkspaceTest::nodeIds(const Object& graph)
{
    QStringList ids;
    for (const QJsonValue& v : graph["nodes"].toArray())
        ids << v.toObject()["id"].toString();
    return ids;
}

QStringList WorkspaceTest::library(WorkflowWorkspaceWidget& e)
{
    QStringList ids;
    for (const QJsonValue& v : e.project()["components"].toArray())
        ids << QString("%1@%2").arg(v.toObject()["id"].toString()).arg(v.toObject()["version"].toInteger());
    return ids;
}

QLineEdit* WorkspaceTest::useField(WorkflowWorkspaceWidget& e, QString name)
{
    QWidget* controls{e.findChild<QWidget*>("useControls")};
    QWidget* fields{controls->findChild<QWidget*>("useFields", Qt::FindDirectChildrenOnly)};
    return fields ? fields->findChild<QLineEdit*>("use-" + name) : nullptr;
}

QAction* WorkspaceTest::entry(QMenu* menu, QString text)
{
    if (menu)
        for (QAction* a : menu->actions())
            if (a->text() == text)
                return a;
    return nullptr;
}

void WorkspaceTest::chooseViewerPort(WorkflowWorkspaceWidget& workspaceWidget, QPoint position, QString group,
                                     QString port, bool checked)
{
    QWidget* targetCanvas{canvas(workspaceWidget)};
    QVERIFY(targetCanvas && targetCanvas->isVisible());
    bool activated{false};
    QTimer::singleShot(0, targetCanvas,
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

QAction* WorkspaceTest::componentAction(WorkflowWorkspaceWidget& e, QString text)
{
    return entry(e.findChild<QMenu*>("componentsMenu"), text);
}

QStringList WorkspaceTest::listedGraphs(WorkflowWorkspaceWidget& e)
{
    QStringList ids;
    for (QAction* action : e.findChild<QMenu*>("graphChoices")->actions())
        ids << action->data().toString();
    return ids;
}

QString WorkspaceTest::checkedGraph(WorkflowWorkspaceWidget& e)
{
    for (QAction* action : e.findChild<QMenu*>("graphChoices")->actions())
        if (action->isChecked())
            return action->data().toString();
    return {};
}

void WorkspaceTest::chooseGraph(WorkflowWorkspaceWidget& e, QString id)
{
    QAction* action{entry(e.findChild<QMenu*>("graphChoices"), id)};
    QVERIFY(action && action->isCheckable());
    action->trigger();
}

void WorkspaceTest::openSettings(WorkflowWorkspaceWidget& e)
{
    QPushButton* button{e.findChild<QPushButton*>("runSettingsButton")};
    QVERIFY(button && button->isVisible());
    if (!e.findChild<QWidget*>("runSettingsPanel")->isVisible())
        QTest::mouseClick(button, Qt::LeftButton);
    QCoreApplication::processEvents();
    QVERIFY(e.findChild<QWidget*>("runSettingsPanel")->isVisible());
}

QAction* WorkspaceTest::libraryAction(WorkflowWorkspaceWidget& e, QString menu, QString text)
{
    return entry(e.findChild<QMenu*>(menu), text);
}

QDialog* WorkspaceTest::componentDialog(WorkflowWorkspaceWidget& e)
{
    return e.findChild<QDialog*>("componentDialog");
}

QStringList WorkspaceTest::cells(QTableWidget* table, int row)
{
    return {table->item(row, 1)->text(), table->item(row, 2)->text(), table->item(row, 3)->text()};
}

QStringList WorkspaceTest::checkedSteps(QListWidget* list)
{
    QStringList ids;
    for (int i{0}; i < list->count(); ++i)
        if (list->item(i)->checkState() == Qt::Checked)
            ids << list->item(i)->data(Qt::UserRole).toString();
    return ids;
}

// Answers the modal dialog the next action opens.
void WorkspaceTest::chooseFile(const QString& path)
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

void WorkspaceTest::answer(QMessageBox::StandardButton choice)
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

void WorkspaceTest::enterText(QString text, bool accept)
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

QMap<QString, MakeTests>& testAreas()
{
    static QMap<QString, MakeTests> areas;
    return areas;
}
