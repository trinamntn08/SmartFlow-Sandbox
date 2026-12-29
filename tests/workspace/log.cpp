#include "support.h"
#include <smartflow/workspaceData.h>
#include <QScopeGuard>
#include <QtWidgets>
#include <stdexcept>

using namespace smartflow;

class LogTests final : public WorkspaceTest
{
    Q_OBJECT

    static QModelIndex nodeIndex(QTableView* table, const QString& id)
    {
        QAbstractItemModel* model{table->model()};
        for (int row{0}; row < model->rowCount(); ++row)
            if (model->index(row, 3).data() == id)
                return model->index(row, 3);
        return {};
    }

    // Opens the Log, waits for a run and makes the row of the node the current one.
    static QTableView* tableAtNode(WorkflowWorkspaceWidget& e, const QString& id)
    {
        QPushButton* toggle{e.findChild<QPushButton*>("logButton")};
        QTableView* table{e.findChild<QTableView*>("logRows")};
        if (!toggle || !table)
            return nullptr;
        toggle->click();
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        e.start();
        if (!QTest::qWaitFor([&] { return done.size() == 1; }))
            return nullptr;
        const QModelIndex index{nodeIndex(table, id)};
        table->setCurrentIndex(index);
        return index.isValid() ? table : nullptr;
    }

    static void pressEnter(QTableView* table)
    {
        QKeyEvent enter{QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier};
        QCoreApplication::sendEvent(table, &enter);
    }

  private slots:

    void embeddedLogLeavesTheHostInCharge()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QByteArray previousDirectory{qgetenv("SMARTFLOW_TEST_DATA_DIR")};
        const auto restoreDirectory{qScopeGuard(
            [&]
            {
                if (previousDirectory.isNull())
                    qunsetenv("SMARTFLOW_TEST_DATA_DIR");
                else
                    qputenv("SMARTFLOW_TEST_DATA_DIR", previousDirectory);
            })};
        QVERIFY(qputenv("SMARTFLOW_TEST_DATA_DIR", directory.path().toUtf8()));

        static QStringList markers;
        markers.clear();
        static QtMessageHandler previous;
        const QtMessageHandler host{[](QtMsgType type, const QMessageLogContext& context, const QString& text)
                                    {
                                        if (type == QtWarningMsg && text.startsWith("Host marker "))
                                            markers.append(text);
                                        else
                                            previous(type, context, text);
                                    }};
        previous = qInstallMessageHandler(host);
        const auto restoreHandler{qScopeGuard([] { qInstallMessageHandler(previous); })};
        qWarning("Host marker before");
        {
            WorkflowWorkspaceWidget e{opts()};
            show(e);
            QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
            e.start();
            QTRY_COMPARE(done.size(), 1);
            QLabel* viewer{e.findChild<QLabel*>("resultValue")};
            QPushButton* toggle{e.findChild<QPushButton*>("logButton")};
            QTableView* table{e.findChild<QTableView*>("logRows")};
            QVERIFY(viewer && toggle && table);
            QCOMPARE(viewer->text(), "21");
            toggle->click();
            QVERIFY(table->isVisible() && table->model()->rowCount() > 0);
            qWarning("Host marker during");
            QVERIFY(qInstallMessageHandler(host) == host);
        }
        qWarning("Host marker after");
        QVERIFY(qInstallMessageHandler(host) == host);
        QCOMPARE(markers, QStringList({"Host marker before", "Host marker during", "Host marker after"}));
        QVERIFY(QDir{directory.path()}.isEmpty());
    }

    void logPanelBelongsToOneWorkspace()
    {
        WorkflowWorkspaceWidget e{opts()};
        WorkflowWorkspaceWidget other{opts()};
        show(e);
        e.resize(1000, 720);
        QPushButton* toggle{e.findChild<QPushButton*>("logButton")};
        QWidget* panel{e.findChild<QWidget*>("logPanel")};
        QTableView* table{e.findChild<QTableView*>("logRows")};
        QTableView* otherTable{other.findChild<QTableView*>("logRows")};
        QToolButton* close{e.findChild<QToolButton*>("logClose")};
        QVERIFY(toggle && panel && table && otherTable && close);
        QVERIFY(!toggle->isChecked() && !panel->isVisible());
        QCOMPARE(toggle->accessibleName(), "Log");
        const Object before{e.project()};
        const int otherRows{otherTable->model()->rowCount()};
        toggle->setFocus();
        QTest::keyClick(toggle, Qt::Key_Space);
        QTRY_VERIFY(panel->isVisible() && toggle->isChecked());
        QCOMPARE(e.width(), 1000);
        QVERIFY(canvas(e)->isVisible() && canvas(e)->height() >= 100);
        QCoreApplication::processEvents();
        QVERIFY2(panel->height() >= 120 && panel->height() < e.height() / 2,
                 qPrintable(QString::number(panel->height())));
        for (QWidget* control : panel->findChildren<QWidget*>())
            if (control->isVisible() && control->focusPolicy() == Qt::StrongFocus &&
                (qobject_cast<QAbstractButton*>(control) || qobject_cast<QComboBox*>(control) ||
                 qobject_cast<QTableView*>(control) || qobject_cast<QLineEdit*>(control)))
                QVERIFY2(!control->accessibleName().isEmpty(), qPrintable(control->objectName()));
        QCOMPARE(table->model()->columnCount(), 5);
        QVERIFY(!e.loadDocument({{"schemaVersion", 1}}));
        QVERIFY(table->model()->rowCount() > 0);
        QCOMPARE(otherTable->model()->rowCount(), otherRows);
        close->click();
        QVERIFY(!toggle->isChecked() && !panel->isVisible());
        QCOMPARE(e.project(), before);
        e.setUseMode(true);
        QVERIFY(toggle->isVisible());
        toggle->click();
        QVERIFY(table->isVisible() && table->model()->rowCount() > 0);
    }

    void logCatchesUpWhenHostShowsWorkspaceAgain()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        Array nodes;
        for (int i{0}; i < 20; ++i)
            nodes.append(node(QString("source-%1").arg(i), "number.source", "constant", {{"value", i}}));
        o.initialWorkflowData = graphOf("example", nodes, {});
        QStackedWidget host;
        auto e{new WorkflowWorkspaceWidget(o)};
        host.addWidget(e);
        host.addWidget(new QWidget);
        host.resize(1000, 720);
        host.show();
        QPushButton* toggle{e->findChild<QPushButton*>("logButton")};
        QTableView* table{e->findChild<QTableView*>("logRows")};
        QComboBox* run{e->findChild<QComboBox*>("logRun")};
        QVERIFY(toggle && table && run);
        QSignalSpy done{e, &WorkflowWorkspaceWidget::finished};
        e->start();
        QTRY_COMPARE(done.size(), 1);
        toggle->click();
        QCOMPARE(run->count(), 2);
        const auto first{e->lastRun()["id"].toString()};
        QScrollBar* bar{table->verticalScrollBar()};
        QTRY_VERIFY(bar->maximum() > 0);
        QTRY_COMPARE(bar->value(), bar->maximum());
        const int before{bar->maximum()};

        host.setCurrentIndex(1);
        QVERIFY(!table->isVisible() && toggle->isChecked());
        e->start();
        QTRY_COMPARE(done.size(), 2);
        host.setCurrentIndex(0);
        QVERIFY(table->isVisible());
        QCOMPARE(run->count(), 3);
        QCOMPARE(run->itemData(1).toString(), e->lastRun()["id"].toString());
        QCOMPARE(run->itemData(2).toString(), first);
        QTRY_VERIFY(bar->maximum() > before);
        QTRY_COMPARE(bar->value(), bar->maximum());
    }

    void filterCopyAndExportLogDetails()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        o.registry.add(numberStep("test.failure", "Failure", {}, {{"only", {}, {}, [](const Invocation&) -> QJsonValue {
                                                                       throw std::runtime_error(
                                                                           u8"line one\n<b>café 東京</b>");
                                                                   }}}));
        o.initialWorkflowData = graphOf("example", {node("bad", "test.failure", "only")}, {});
        WorkflowWorkspaceWidget e{o};
        show(e);
        QPushButton* toggle{e.findChild<QPushButton*>("logButton")};
        QTableView* table{e.findChild<QTableView*>("logRows")};
        QComboBox* level{e.findChild<QComboBox*>("logLevel")};
        QComboBox* category{e.findChild<QComboBox*>("logCategory")};
        QComboBox* run{e.findChild<QComboBox*>("logRun")};
        QLineEdit* search{e.findChild<QLineEdit*>("logSearch")};
        QToolButton* details{e.findChild<QToolButton*>("logDetails")};
        QPlainTextEdit* text{e.findChild<QPlainTextEdit*>("logText")};
        QToolButton* copy{e.findChild<QToolButton*>("logCopy")};
        QToolButton* save{e.findChild<QToolButton*>("logExport")};
        QToolButton* clear{e.findChild<QToolButton*>("logClear")};
        QVERIFY(toggle && table && level && category && run && search && details && text && copy && save && clear);
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        e.start();
        QTRY_COMPARE(done.size(), 1);
        const auto first{e.lastRun()["id"].toString()};
        e.start();
        QTRY_COMPARE(done.size(), 2);
        toggle->click();
        category->setCurrentText("Step");
        level->setCurrentText("Error");
        search->setText("CAFÉ");
        QAbstractItemModel* rows{table->model()};
        QCOMPARE(rows->rowCount(), 2);
        QVERIFY(run->findData(first) > 0);
        run->setCurrentIndex(run->findData(first));
        QCOMPARE(rows->rowCount(), 1);
        QCOMPARE(rows->index(0, 3).data().toString(), "bad");
        table->selectRow(0);
        details->click();
        QVERIFY(text->isVisible() && text->isReadOnly());
        QVERIFY(text->toPlainText().contains("line one\n<b>café 東京</b>"));
        copy->click();
        const QString copied{QApplication::clipboard()->text()};
        QVERIFY(copied.contains(first) && copied.contains("<b>café 東京</b>"));
        QApplication::clipboard()->clear();
        table->setFocus();
        QTest::keySequence(table, QKeySequence::Copy);
        QCOMPARE(QApplication::clipboard()->text(), copied);
        const QString path{tmp.filePath("log.txt")};
        chooseFile(path);
        save->click();
        QFile file{path};
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QString exported{QString::fromUtf8(file.readAll())};
        QCOMPARE(exported.trimmed(), copied.trimmed());
        search->setText("absent");
        QCOMPARE(rows->rowCount(), 0);
        QVERIFY(!save->isEnabled() && !copy->isEnabled() && text->toPlainText().isEmpty());
        const Object report{e.lastRun()};
        clear->click();
        search->clear();
        level->setCurrentIndex(0);
        category->setCurrentIndex(0);
        QCOMPARE(rows->rowCount(), 0);
        QCOMPARE(run->count(), 1);
        QCOMPARE(e.lastRun(), report);
    }

    void pauseAndResumeWithPythonTraceback()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        o.context = {{"fail", true}};
        WorkflowWorkspaceWidget e{o};
        show(e);
        QPushButton* toggle{e.findChild<QPushButton*>("logButton")};
        QTableView* table{e.findChild<QTableView*>("logRows")};
        QToolButton* pause{e.findChild<QToolButton*>("logPause")};
        QToolButton* follow{e.findChild<QToolButton*>("logFollow")};
        QToolButton* details{e.findChild<QToolButton*>("logDetails")};
        QPlainTextEdit* text{e.findChild<QPlainTextEdit*>("logText")};
        QLineEdit* search{e.findChild<QLineEdit*>("logSearch")};
        QVERIFY(toggle && table && pause && follow && details && text && search);
        toggle->click();
        QVERIFY(follow->isChecked());
        pause->click();
        const int before{table->model()->rowCount()};
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        e.start();
        QTRY_COMPARE(done.size(), 1);
        QCOMPARE(table->model()->rowCount(), before);
        pause->click();
        QTRY_VERIFY(table->model()->rowCount() > before);
        QTRY_COMPARE(table->verticalScrollBar()->value(), table->verticalScrollBar()->maximum());
        search->setText("Traceback");
        const QModelIndex failure{nodeIndex(table, "scale")};
        QVERIFY(failure.isValid());
        table->setCurrentIndex(failure);
        details->click();
        QVERIFY(text->toPlainText().contains("Traceback"));
        QVERIFY(text->toPlainText().contains("deliberate test error"));
    }

    void logActivationFollowsComponentAndGanttSelection()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        o.initialWorkflowData = readFile(example("component.project.json"));
        WorkflowWorkspaceWidget e{o};
        show(e);
        QPushButton* toggle{e.findChild<QPushButton*>("logButton")};
        QTableView* table{e.findChild<QTableView*>("logRows")};
        QTreeWidget* gantt{e.findChild<QTreeWidget*>("ganttRows")};
        QCheckBox* selection{e.findChild<QCheckBox*>("logSelection")};
        QVERIFY(toggle && table && gantt && selection);
        toggle->click();
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        e.start();
        QTRY_COMPARE(done.size(), 1);
        const auto activate{[&](const QString& id)
                            {
                                const QModelIndex index{nodeIndex(table, id)};
                                QVERIFY(index.isValid());
                                table->setCurrentIndex(index);
                                table->setFocus();
                                QTest::keyClick(table, Qt::Key_Return);
                            }};
        activate("source");
        QTRY_COMPARE(e.workspace()["selection"].toString(), "source");
        QVERIFY(gantt->currentItem());
        QCOMPARE(gantt->currentItem()->text(0), "source");
        selection->click();
        QVERIFY(!nodeIndex(table, "tool.first").isValid());
        QVERIFY(nodeIndex(table, "source").isValid());
        selection->click();
        activate("tool.first");
        QTRY_COMPARE(e.workspace()["selection"].toString(), "tool");
        selection->click();
        QVERIFY(nodeIndex(table, "tool.first").isValid());
        QVERIFY(nodeIndex(table, "tool.second").isValid());
        QVERIFY(!nodeIndex(table, "source").isValid());
        selection->click();
        e.setUseMode(true);
        activate("source");
        QCoreApplication::processEvents();
        QVERIFY(e.useMode());
        QCOMPARE(e.workspace()["selection"].toString(), "tool");
        e.setUseMode(false);
        QVERIFY(e.expandInstance("tool"));
        const Object expanded{e.project()};
        activate("tool.first");
        QCoreApplication::processEvents();
        QCOMPARE(e.project(), expanded);
    }

    void logFollowsLiveStepsAndCountsWhilePaused()
    {
        WorkflowWorkspaceWidgetOptions o{lab()};
        Array nodes;
        for (int i{0}; i < 30; ++i)
            nodes.append(node(QString("source-%1").arg(i), "number.source", "constant", {{"value", i}}));
        nodes.append(node("slow", "lab.slow", "only"));
        o.initialWorkflowData = graphOf("example", nodes, {wire("source-0", "number", "slow")});
        WorkflowWorkspaceWidget e{o};
        show(e);
        QPushButton* toggle{e.findChild<QPushButton*>("logButton")};
        QTableView* table{e.findChild<QTableView*>("logRows")};
        QToolButton* pause{e.findChild<QToolButton*>("logPause")};
        QToolButton* follow{e.findChild<QToolButton*>("logFollow")};
        QVERIFY(toggle && table && pause && follow);
        toggle->click();
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        held = true;
        const QScopeGuard release{[this] { held = false; }};
        e.start();
        QVERIFY(reaches(e, "slow", "running"));
        QScrollBar* bar{table->verticalScrollBar()};
        QTRY_VERIFY(bar->maximum() > 0);
        QTRY_COMPARE(bar->value(), bar->maximum());
        follow->click();
        bar->setValue(0);
        pause->click();
        const int before{table->model()->rowCount()};
        held = false;
        QTRY_COMPARE(done.size(), 1);
        QCOMPARE(table->model()->rowCount(), before);
        QVERIFY(shows(e, "Paused"));
        pause->click();
        QVERIFY(table->model()->rowCount() > before);
        QCOMPARE(bar->value(), 0);
        follow->click();
        QTRY_COMPARE(bar->value(), bar->maximum());
    }

    void chosenRunLeavesTheHistory()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        Array nodes;
        for (int i{0}; i < 64; ++i)
            nodes.append(node(QString("source-%1").arg(i), "number.source", "constant", {{"value", i}}));
        o.initialWorkflowData = graphOf("example", nodes, {});
        WorkflowWorkspaceWidget e{o};
        show(e);
        QPushButton* toggle{e.findChild<QPushButton*>("logButton")};
        QTableView* table{e.findChild<QTableView*>("logRows")};
        QComboBox* run{e.findChild<QComboBox*>("logRun")};
        QVERIFY(toggle && table && run);
        toggle->click();
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        e.start();
        QTRY_COMPARE(done.size(), 1);
        const auto first{e.lastRun()["id"].toString()};
        run->setCurrentIndex(run->findData(first));
        const int rows{table->model()->rowCount()};
        QVERIFY(rows > 64);
        QScrollBar* bar{table->verticalScrollBar()};
        QTRY_VERIFY(bar->maximum() > 20);
        bar->setValue(20);
        for (int i{2}; run->findData(first) > 0 && i < 40; ++i)
        {
            QCOMPARE(run->currentData().toString(), first);
            e.setInputContext({{"attempt", i}}); // steps run again instead of being reused
            e.start();
            QTRY_COMPARE(done.size(), i);
            if (i == 2)
                QCOMPARE(bar->value(), 20); // Another run is hidden by the filter.
        }
        QCOMPARE(run->findData(first), -1);
        QCOMPARE(run->currentText(), "All runs");
        QCOMPARE(table->model()->rowCount(), 2000);
        QCOMPARE(run->itemData(1).toString(), e.lastRun()["id"].toString());
        QVERIFY(run->count() > 2000 / rows);
    }

    void logActivationChecksTheNodeAgain_data()
    {
        QTest::addColumn<bool>("useMode");
        QTest::addColumn<QString>("graphId");
        QTest::addColumn<QString>("firstNode");
        QTest::newRow("Use mode") << true << QString{} << QString{};
        QTest::newRow("another graph with the node") << false << "another"
                                                     << "source";
        QTest::newRow("the same graph without the node") << false << "number-scale"
                                                         << "first";
    }

    void logActivationChecksTheNodeAgain()
    {
        QFETCH(bool, useMode);
        QFETCH(QString, graphId);
        QFETCH(QString, firstNode);
        WorkflowWorkspaceWidget e{opts()};
        show(e);
        QTableView* table{tableAtNode(e, "source")};
        QVERIFY(table);
        QCOMPARE(e.activeGraph()["id"].toString(), "number-scale");
        pressEnter(table);
        QCOMPARE(e.workspace()["selection"].toString(), "scale");

        // The workspace changes before the event loop gets to the selection.
        if (useMode)
            e.setUseMode(true);
        else
        {
            Object next{placed({node(firstNode, "number.source", "constant", {{"value", 1}}),
                                node("other", "number.source", "constant", {{"value", 2}})},
                               {}, {{firstNode, {16, 20}}, {"other", {243, 20}}})};
            auto graph{next["graph"].toObject()};
            graph["id"] = graphId;
            next["graph"] = graph;
            next["selection"] = "other";
            QVERIFY(e.loadDocument(next));
        }
        QCOMPARE(e.useMode(), useMode);
        const auto selected{e.workspace()["selection"].toString()};
        QCOMPARE(selected, useMode ? "scale" : "other");
        QSignalSpy changes{&e, &WorkflowWorkspaceWidget::selectionChanged};
        QCoreApplication::processEvents();
        QCOMPARE(changes.size(), 0);
        QCOMPARE(e.workspace()["selection"].toString(), selected);
    }

    void closingWorkspaceCancelsLogActivation()
    {
        auto e{std::make_unique<WorkflowWorkspaceWidget>(opts())};
        show(*e);
        QWidget* panel{e->findChild<QWidget*>("logPanel")};
        QTableView* table{tableAtNode(*e, "source")};
        QVERIFY(panel && table);
        QSignalSpy changes{e.get(), &WorkflowWorkspaceWidget::selectionChanged};
        pressEnter(table);
        // The workspace has lost its state here, but still has its child widgets.
        bool delivered{false};
        connect(e.get(), &QObject::destroyed, this,
                [&]
                {
                    QCoreApplication::sendPostedEvents(panel, QEvent::MetaCall);
                    delivered = true;
                });
        e.reset();
        QVERIFY(delivered);
        QCOMPARE(changes.size(), 0);
    }

    void hostCanDeleteWorkspaceDuringLogActivation_data()
    {
        QTest::addColumn<bool>("doubleClick");
        QTest::newRow("Enter") << false;
        QTest::newRow("double-click") << true;
    }

    void hostCanDeleteWorkspaceDuringLogActivation()
    {
        QFETCH(bool, doubleClick);
        WorkflowWorkspaceWidget other{opts()};
        auto e{std::make_unique<WorkflowWorkspaceWidget>(opts())};
        show(*e);
        QTableView* table{tableAtNode(*e, "source")};
        QVERIFY(table);
        connect(
            e.get(), &WorkflowWorkspaceWidget::selectionChanged, this, [&] { e.reset(); }, Qt::DirectConnection);
        if (doubleClick)
        {
            QWidget* viewport{table->viewport()};
            table->scrollTo(table->currentIndex());
            const QPoint cell{table->visualRect(table->currentIndex()).center()};
            QVERIFY(viewport->rect().contains(cell));
            QTest::mouseClick(viewport, Qt::LeftButton, {}, cell);
            QVERIFY(e);
            QTest::mouseDClick(viewport, Qt::LeftButton, {}, cell);
            QVERIFY(e); // Qt still uses the table until the double-click has returned
            QTest::mouseRelease(viewport, Qt::LeftButton, {}, cell);
        }
        else
            pressEnter(table);
        QVERIFY(e);
        QTRY_VERIFY(!e);
        QTableView* remaining{other.findChild<QTableView*>("logRows")};
        QVERIFY(remaining);
        const int before{remaining->model()->rowCount()};
        QVERIFY(!other.loadDocument({{"schemaVersion", 1}}));
        QVERIFY(remaining->model()->rowCount() > before);
    }
};

static const TestArea<LogTests> area{"log"};
#include "log.moc"
