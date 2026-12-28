#include "support.h"
#include "imageDemo.h"
#include "imageViewerWidget.h"
#include "../../src/workspace/ui/widgetHelpers.h"
#include "../../src/workspace/ui/workspaceGanttPanel.h"
#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <smartflow/project.h>
#include <smartflow/workspaceData.h>
#include <QSignalBlocker>
#include <QScopeGuard>
#include <QtWidgets>

using namespace smartflow;

/// @brief Runs, Live updates, cancellation, the cache and the timeline.
class RunTests final : public WorkspaceTest
{
    Q_OBJECT

    // The middle of the status line under a card. The cards are 226 apart at 75% zoom.
    static QPoint statusLine(int index)
    {
        return QPoint(qRound(8 + .75 * (16 + 226 * index + 94)), 85);
    }

    // The green of a step that worked and the grey of one that did not run to its end, on dark cards.
    static bool settled(QColor c)
    {
        return c.green() > 180 && c.green() - c.red() > 50 && c.blue() < 200;
    }

    static bool muted(QColor c)
    {
        return c.red() > 95 && c.red() < 135 && c.green() > c.red() && c.blue() > c.green() && c.blue() - c.red() < 45;
    }

    // What color a status line has to the eye on a light card, or its value if it is none of the three.
    static QString lineOnLight(QWidget* canvas, QPoint at)
    {
        QColor line{Qt::white}; // the darkest pixel, because the edges of the line mix with the card
        painted(canvas, at,
                [&](QColor pixel)
                {
                    if (qGray(pixel.rgb()) < qGray(line.rgb()))
                        line = pixel;
                    return false;
                });
        const int red{line.red()};
        const int green{line.green()};
        const int blue{line.blue()};
        if (red < 190 && red - green > 50)
            return "red";
        if (green < 150 && green - qMax(red, blue) > 40)
            return "green";
        // The tint of blue tells the line from the outline of the card, which is a neutral grey.
        if (red > 110 && blue < 170 && green > red && blue > green && blue - red < 30)
            return "grey";
        return line.name();
    }

    // Makes the font of the application this many times as large until the returned guard goes away.
    static auto enlargeFont(double factor)
    {
        const QFont usual{QApplication::font()};
        QFont larger{usual};
        larger.setPointSizeF(factor * usual.pointSizeF());
        QApplication::setFont(larger);
        return qScopeGuard([usual] { QApplication::setFont(usual); });
    }

    // A window of this size after a run of two steps, the second one with this name.
    std::unique_ptr<WorkflowWorkspaceWidget> finishedRun(const QString& step, QSize window)
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        o.initialWorkflowData = graphOf("two",
                                        {node("source", "number.source", "constant", {{"value", 7}}),
                                         node(step, "number.scale", "multiply-native", {{"factor", 3}})},
                                        {wire("source", "number", step)});
        auto e{std::make_unique<WorkflowWorkspaceWidget>(o)};
        e->resize(window);
        e->show();
        QSignalSpy done{e.get(), &WorkflowWorkspaceWidget::finished};
        e->start();
        if (!QTest::qWaitFor([&] { return !done.isEmpty(); }, 5000))
            QTest::qFail("The run did not end.", __FILE__, __LINE__);
        QCoreApplication::processEvents(); // the columns follow the width of the panel a little later
        return e;
    }

    static void setLightCanvasPalette(QWidget* canvas)
    {
        QPalette palette{canvas->palette()};
        palette.setColor(QPalette::Window, Qt::white);
        palette.setColor(QPalette::Base, Qt::white);
        canvas->setPalette(palette);
    }

  private slots:

    void viewChangesKeepGanttRows()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        auto graph{o.initialWorkflowData["graph"].toObject()};
        auto nodes = graph["nodes"].toArray();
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

    void ganttRowsNameEachStep()
    {
        const Object graph{workspaceOf(readProject(readFile(example("component.project.json"))))["graph"].toObject()};
        const auto listed{[&](const Object& scopes)
                          {
                              QStringList lines;
                              for (const GanttRow& row : ganttRows(graph, scopes))
                                  lines << row.label + " | " + row.step + " | " + row.node;
                              return lines;
                          }};
        QCOMPARE(listed(flattened(graph)["scopes"].toObject()),
                 QStringList({"source | source | source", "tool / first | tool.first | tool",
                              "tool / second | tool.second | tool"}));
        // Without steps of its own in the run, an instance has one row.
        QCOMPARE(listed({}), QStringList({"source | source | source", "tool | tool | tool"}));

        QTreeWidgetItem item;
        const GanttRow row{"tool / first", "tool.first", "tool"};
        const auto texts{[&] {
            return QStringList{item.text(0), item.text(1), item.text(2), item.text(3), item.text(4)};
        }};
        showRow(item, row, {{"status", "ready"}, {"readyMs", 2}}, 10);
        QCOMPARE(texts(), QStringList({"tool / first", "ready", "", "—", "—"}));
        QCOMPARE(item.data(0, Qt::UserRole).toString(), "tool");
        QVERIFY(!item.data(2, Qt::UserRole).toJsonObject().contains("finishedMs"));
        showRow(item, row, {{"status", "running"}, {"fraction", .25}, {"readyMs", 2}, {"startedMs", 5}}, 10);
        QCOMPARE(texts(), QStringList({"tool / first", "running 25%", "", "3.00 ms", "—"}));
        // The bar of a running step reaches to now.
        QCOMPARE(item.data(2, Qt::UserRole).toJsonObject()["finishedMs"].toDouble(), 10.);
        showRow(item, row,
                {{"status", "failed"},
                 {"readyMs", 2},
                 {"startedMs", 5},
                 {"finishedMs", 9},
                 {"reason", "Trace\n <b>bad</b> "}},
                12);
        QCOMPARE(texts(), QStringList({"tool / first", "failed", "", "3.00 ms", "4.00 ms"}));
        QCOMPARE(item.toolTip(0), Qt::convertFromPlainText("tool / first\n<b>bad</b>", Qt::WhiteSpaceNormal));
        for (int column{1}; column < 5; ++column)
            QCOMPARE(item.toolTip(column), Qt::convertFromPlainText("<b>bad</b>", Qt::WhiteSpaceNormal));
        const auto timing{item.data(2, Qt::UserRole).toJsonObject()};
        QCOMPARE(timing["finishedMs"].toDouble(), 9.);
        QCOMPARE(timing["duration"].toDouble(), 12.);
        // The reason goes with the tooltip when the row shows a new run.
        showRow(item, row, {{"status", "waiting"}}, 1);
        QCOMPARE(texts(), QStringList({"tool / first", "waiting", "", "—", "—"}));
        QCOMPARE(item.toolTip(0), Qt::convertFromPlainText("tool / first", Qt::WhiteSpaceNormal));
        for (int column{1}; column < 5; ++column)
            QCOMPARE(item.toolTip(column), QString());
    }

    void ganttColumnsFitTheirText_data()
    {
        QTest::addColumn<int>("width");
        // The font of the offscreen platform is about twice as wide as a usual one.
        QTest::newRow("with room for every text") << 2880;
        QTest::newRow("narrow") << 1440;
    }

    void ganttColumnsFitTheirText()
    {
        QFETCH(int, width);
        const QFont usual{QApplication::font()};
        const auto restoreFont{qScopeGuard([&] { QApplication::setFont(usual); })};
        QFont larger{usual};
        larger.setPointSizeF(2 * usual.pointSizeF());
        QApplication::setFont(larger);
        const QString longName{"a-step-with-a-name-that-would-push-the-bars-out-of-the-panel"};
        WorkflowWorkspaceWidgetOptions o{opts()};
        const auto busy{[](const Invocation& c) -> QJsonValue
                        {
                            for (int percent{0}; percent <= 100; percent += 5)
                            {
                                c.progress(percent / 100.);
                                QThread::msleep(10);
                            }
                            return 1;
                        }};
        o.registry.add(numberStep("test.busy", "Busy step", {}, {{"only", {}, {}, busy}}));
        o.initialWorkflowData =
            graphOf("columns", {node("short", "test.busy", "only"), node(longName, "test.busy", "only")}, {});
        WorkflowWorkspaceWidget e{o};
        e.resize(width, 940);
        e.show();
        QCoreApplication::processEvents();
        QTreeWidget* tree{e.findChild<QTreeWidget*>("ganttRows")};
        QVERIFY(tree);
        const auto textWidth{[&](int row, int column)
                             { return tree->sizeHintForIndex(tree->model()->index(row, column)).width(); }};
        QSet<QList<int>> widths;
        bool cut{false};
        connect(&e, &WorkflowWorkspaceWidget::progress, &e,
                [&]
                {
                    if (tree->topLevelItemCount() == 2)
                        widths << QList<int>{tree->columnWidth(0), tree->columnWidth(1), tree->columnWidth(3),
                                             tree->columnWidth(4)};
                    for (int row{0}; row < tree->topLevelItemCount(); ++row)
                        for (int column : {1, 3, 4})
                            cut |= tree->columnWidth(column) < textWidth(row, column);
                });
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        for (int column{0}; column < tree->columnCount(); ++column)
        {
            const QString title{tree->headerItem()->text(column)};
            QVERIFY2(tree->columnWidth(column) >= tree->header()->sectionSizeHint(column), qPrintable(title));
            QVERIFY2(tree->columnWidth(column) >= textWidth(0, column), qPrintable(title));
        }
        QVERIFY(!cut);
        // Progress updates leave the columns where they are, unless a narrow panel had to use the room kept for them.
        if (width > 1440)
            QCOMPARE(widths.size(), 1);
        // A long name leaves room for the bars, and its tooltip has all of it.
        QVERIFY(tree->columnWidth(0) < textWidth(1, 0));
        QVERIFY(tree->topLevelItem(1)->toolTip(0).contains(longName));
        // A step that runs for days widens its column.
        tree->topLevelItem(0)->setText(4, "1234567890.12 ms");
        QVERIFY(tree->columnWidth(4) >= textWidth(0, 4));
    }

    void ganttNumbersFitANarrowPanel_data()
    {
        QTest::addColumn<double>("fontFactor");
        QTest::addColumn<QSize>("window");
        QTest::addColumn<QString>("step");
        const QString longName{"a-step-with-a-name-that-would-push-the-bars-out-of-the-panel"};
        // The font of the offscreen platform is about twice as wide as a usual one, and so are these windows.
        QTest::newRow("large font") << 1.5 << QSize(1480, 800) << "scale";
        QTest::newRow("large font, long name") << 1.5 << QSize(1480, 800) << longName;
        QTest::newRow("long name") << 1. << QSize(980, 680) << longName;
        QTest::newRow("wide window") << 1. << QSize(1600, 900) << "scale";
    }

    void ganttNumbersFitANarrowPanel()
    {
        QFETCH(double, fontFactor);
        QFETCH(QSize, window);
        QFETCH(QString, step);
        const auto restoreFont{enlargeFont(fontFactor)};
        const auto e{finishedRun(step, window)};
        QTreeWidget* tree{e->findChild<QTreeWidget*>("ganttRows")};
        QVERIFY(tree);
        const QHeaderView* header{tree->header()};
        const auto textWidth{[&](int row, int column)
                             { return tree->sizeHintForIndex(tree->model()->index(row, column)).width(); }};
        QStringList columns;
        for (int column{0}; column < tree->columnCount(); ++column)
            columns << QString::number(tree->columnWidth(column));
        const QString seen{QString("%1 in %2").arg(columns.join(", ")).arg(tree->viewport()->width())};
        for (int column{0}; column < tree->columnCount(); ++column)
            QVERIFY2(tree->columnWidth(column) >= header->sectionSizeHint(column), qPrintable(seen));
        for (int column : {1, 3, 4})
        {
            const int right{header->sectionViewportPosition(column) + tree->columnWidth(column)};
            QVERIFY2(right <= tree->viewport()->width(), qPrintable(seen));
            QVERIFY2(tree->columnWidth(column) >= qMax(textWidth(0, column), textWidth(1, column)), qPrintable(seen));
        }
        QCOMPARE(tree->horizontalScrollBar()->maximum(), 0);
        // Only a long name is shortened, and its tooltip has all of it.
        QCOMPARE(tree->columnWidth(0) < textWidth(1, 0), step != "scale");
        QVERIFY(tree->topLevelItem(1)->toolTip(0).contains(step));
        if (window.width() >= 1600)
        {
            // With enough room the columns are ready for the longest texts of a run, and the bars get the rest.
            QCOMPARE(tree->columnWidth(1), widget_helpers::columnWidth(*tree, "running 100%"));
            QCOMPARE(tree->columnWidth(4), widget_helpers::columnWidth(*tree, "0000.00 ms"));
            QCOMPARE(header->length(), tree->viewport()->width());
        }
    }

    void ganttToolsFitANarrowPanel_data()
    {
        QTest::addColumn<double>("fontFactor");
        QTest::addColumn<QSize>("window");
        QTest::newRow("large font") << 1.5 << QSize(820, 680);
        QTest::newRow("wide window") << 1. << QSize(1600, 900);
    }

    void ganttToolsFitANarrowPanel()
    {
        QFETCH(double, fontFactor);
        QFETCH(QSize, window);
        const auto restoreFont{enlargeFont(fontFactor)};
        const auto e{finishedRun("scale", window)};
        const QWidget* tools{e->findChild<QWidget*>("timelineTools")};
        QVERIFY(tools);
        const QLabel* legend{tools->findChild<QLabel*>()};
        const int flags{int(legend->alignment()) | (legend->wordWrap() ? int(Qt::TextWordWrap) : 0)};
        const QRect needed{legend->fontMetrics().boundingRect(legend->contentsRect(), flags, legend->text())};
        const QRect visible{legend->visibleRegion().boundingRect()};
        QVERIFY2(visible.width() >= needed.width() && visible.height() >= needed.height(),
                 qPrintable(QString("%1x%2 of %3x%4 pixels")
                                .arg(visible.width())
                                .arg(visible.height())
                                .arg(needed.width())
                                .arg(needed.height())));
        const auto buttons{tools->findChildren<QPushButton*>()};
        QCOMPARE(buttons.size(), 3);
        for (const QPushButton* button : buttons)
        {
            QVERIFY(button->width() >= button->sizeHint().width());
            QCOMPARE(button->visibleRegion().boundingRect(), button->rect());
        }
        if (window.width() >= 1600)
            QCOMPARE(tools->height(), buttons.first()->sizeHint().height()); // the legend stays on one line
    }

    void ganttZoomButtonsHaveNames()
    {
        WorkflowWorkspaceWidget e{opts()};
        QMap<QString, QString> names;
        for (const QPushButton* button : e.findChild<QWidget*>("timelineTools")->findChildren<QPushButton*>())
        {
            names[button->text()] = button->accessibleName();
            QCOMPARE(button->toolTip(), button->accessibleName());
        }
        QCOMPARE(names,
                 (QMap<QString, QString>{{"−", "Zoom timeline out"}, {"+", "Zoom timeline in"}, {"Fit run", ""}}));
    }

    void timelineStaysUsableDuringARun_data()
    {
        QTest::addColumn<QString>("action");
        QTest::newRow("scroll") << "scroll";
        QTest::newRow("click") << "click";
        QTest::newRow("keyboard") << "keyboard";
    }

    void timelineStaysUsableDuringARun()
    {
        QFETCH(QString, action);
        // More rows than the timeline can show, and a last step that keeps reporting progress.
        WorkflowWorkspaceWidgetOptions o{opts()};
        const auto busy{[this](const Invocation& c) -> QJsonValue
                        {
                            for (int step{0}; held && !c.cancelled(); ++step)
                            {
                                c.progress(step % 100 / 100.);
                                QThread::msleep(20);
                            }
                            return 1;
                        }};
        o.registry.add(numberStep("test.busy", "Busy step", {}, {{"only", {}, {}, busy}}));
        Array nodes;
        for (int i{1}; i <= 40; ++i)
            nodes.append(node(QString("step-%1").arg(i), "number.source", "constant", {{"value", i}}));
        nodes.append(node("busy", "test.busy", "only"));
        o.initialWorkflowData =
            Object{{"workspaceVersion", 1}, {"graph", graphOf("busy", nodes, {})}, {"selection", "step-1"}};
        WorkflowWorkspaceWidget e{o};
        show(e);
        QTreeWidget* tree{e.findChild<QTreeWidget*>("ganttRows")};
        QVERIFY(tree);
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        QSignalSpy updates{&e, &WorkflowWorkspaceWidget::progress};
        const auto moreUpdates{[&]
                               {
                                   const qsizetype seen{updates.size()};
                                   return QTest::qWaitFor([&] { return updates.size() >= seen + 5; }, 5000);
                               }};
        held = true;
        e.start();
        QVERIFY(reaches(e, "busy", "running"));
        QVERIFY(moreUpdates());
        QCOMPARE(tree->topLevelItemCount(), 41);
        // The first rows bring a vertical scroll bar, and the columns then shrink to fit beside it.
        QScrollBar* bar{tree->verticalScrollBar()};
        QTRY_VERIFY(bar->isVisible() && !tree->horizontalScrollBar()->isVisible());
        tree->parentWidget()->layout()->activate();
        bar->setValue(bar->maximum());
        const QPoint last{tree->visualItemRect(tree->topLevelItem(39)).center()};
        QVERIFY(tree->viewport()->rect().contains(last));
        if (action == "scroll")
        {
            QVERIFY(moreUpdates());
            QCOMPARE(bar->value(), bar->maximum());
        }
        else if (action == "click")
        {
            QTest::mousePress(tree->viewport(), Qt::LeftButton, {}, last);
            QVERIFY(moreUpdates());
            QTest::mouseRelease(tree->viewport(), Qt::LeftButton, {}, last);
            QCOMPARE(e.workspace()["selection"].toString(), "step-40");
            QCOMPARE(bar->value(), bar->maximum());
            QCOMPARE(tree->selectedItems(), QList<QTreeWidgetItem*>{tree->topLevelItem(39)});
        }
        else
        {
            tree->setFocus();
            QTest::keyClick(tree, Qt::Key_End);
            QVERIFY(moreUpdates());
            QTest::keyClick(tree, Qt::Key_Up);
            QVERIFY(moreUpdates());
            QCOMPARE(tree->currentItem()->text(0), "step-40");
            QTest::keyClick(tree, Qt::Key_Return);
            QCOMPARE(e.workspace()["selection"].toString(), "step-40");
        }
        // The rows still follow the run.
        QVERIFY(tree->topLevelItem(40)->text(1).startsWith("running"));
        held = false;
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QCOMPARE(tree->topLevelItem(40)->text(1), "complete");
        QVERIFY(tree->topLevelItem(40)->text(4).endsWith(" ms"));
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

    void waitingRunIsAnnounced_data()
    {
        QTest::addColumn<QString>("ending");
        QTest::addColumn<QString>("after"); // the status right after the ending
        QTest::addColumn<QString>("later"); // the status after the previous run has stopped too
        const QString waiting{"Waiting for the previous run…"};
        const QString complete{"Pipeline complete."};
        QTest::newRow("previous run stops") << QString{} << waiting << complete;
        QTest::newRow("edit") << QString{"edit"} << waiting << complete;
        QTest::newRow("edit that cannot run") << QString{"invalid"} << waiting << QString{"Ready"};
        QTest::newRow("other input") << QString{"input"} << waiting << complete;
        QTest::newRow("live updates on") << QString{"live"} << waiting << complete;
        QTest::newRow("live updates on and off") << QString{"live-off"} << waiting << complete;
        QTest::newRow("graph replaced") << QString{"replace"} << QString{"Ready"} << QString{"Ready"};
        QTest::newRow("cancel") << QString{"cancel"} << QString{"Ready"} << QString{"Ready"};
        QTest::newRow("cancel after the previous run") << QString{"late-cancel"} << waiting << QString{"Ready"};
    }

    // Run waits when an edit has ended the run on screen but its step still keeps its thread.
    void waitingRunIsAnnounced()
    {
        QFETCH(QString, ending);
        QFETCH(QString, after);
        QFETCH(QString, later);
        WorkflowWorkspaceWidgetOptions o{lab()};
        const Object graph{graphOf(
            "held",
            {node("hold", "lab.hold", "only"), node("scale", "number.scale", "multiply-native", {{"factor", 3}})},
            {wire("hold", "number", "scale")})};
        o.initialWorkflowData = Object{{"workspaceVersion", 1}, {"graph", graph}, {"selection", "scale"}};
        active = 0;
        held = true;
        WorkflowWorkspaceWidget e{o};
        const auto release{qScopeGuard([&] { held = false; })};
        show(e);
        QLabel* status{e.findChild<QLabel*>("status")};
        QLabel* progress{e.findChild<QLabel*>("useProgress")};
        const auto useText{[](const QString& text) { return text == "Ready" ? QString{"Not run yet"} : text; }};
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(active.load(), 1, 5000);
        setParam(e, "factor", "5");
        QCOMPARE(status->text(), "Ready");
        QTest::mouseClick(e.findChild<QPushButton*>("run"), Qt::LeftButton);
        QCOMPARE(status->text(), "Waiting for the previous run…");
        QCOMPARE(status->toolTip(), status->text());
        QCOMPARE(progress->text(), status->text());

        if (ending == "edit")
            setParam(e, "factor", "6");
        else if (ending == "invalid")
            emit combo(e, "number input")->activated(0); // Disconnected
        else if (ending == "input")
            e.setInputContext({{"revision", 2}});
        else if (ending == "replace")
            QVERIFY(e.loadDocument(sourceGraph("other", 5)));
        else if (ending == "cancel")
            e.cancel();
        else if (ending == "late-cancel")
        {
            // The previous run has stopped, but the waiting one has not started yet.
            held = false;
            QThreadPool::globalInstance()->waitForDone();
            QMetaObject::invokeMethod(&e, [&] { e.cancel(); }, Qt::QueuedConnection);
        }
        else if (ending.startsWith("live"))
            e.setLiveUpdates(true);
        if (ending == "live-off")
            e.setLiveUpdates(false);
        QCOMPARE(status->text(), after);
        QCOMPARE(progress->text(), useText(after));
        held = false;
        QTRY_COMPARE_WITH_TIMEOUT(active.load(), 0, 5000);
        QTRY_COMPARE_WITH_TIMEOUT(status->text(), later, 5000);
        QCOMPARE(progress->text(), later == "Ready" ? useText(later) : QString{"2/2 steps · complete"});
    }

    void runRequestedDuringInvalidationIsAnnounced()
    {
        WorkflowWorkspaceWidgetOptions o{lab()};
        o.initialWorkflowData = graphOf("held", {node("hold", "lab.hold", "only", {{"value", 1}})}, {});
        held = true;
        WorkflowWorkspaceWidget e{o};
        const auto release{qScopeGuard([&] { held = false; })};
        show(e);
        QLabel* status{e.findChild<QLabel*>("status")};
        e.start();
        QVERIFY(reaches(e, "hold", "running"));
        connect(&e, &WorkflowWorkspaceWidget::lastRunInvalidated, &e, &WorkflowWorkspaceWidget::start);
        e.setInputContext({{"revision", 2}});
        QCOMPARE(status->text(), "Waiting for the previous run…");
        held = false;
        QTRY_COMPARE_WITH_TIMEOUT(status->text(), "Pipeline complete.", 5000);
    }

    void focusReturnsToTheRunButtonAfterCancel_data()
    {
        QTest::addColumn<QString>("meanwhile");
        QTest::newRow("untouched") << QString{};
        QTest::newRow("tab") << QString{"tab"};
        QTest::newRow("tab and back") << QString{"back"};
        QTest::newRow("open settings") << QString{"settings"};
    }

    // Cancel disables its own button until the run has stopped, and Qt then moves the focus on.
    void focusReturnsToTheRunButtonAfterCancel()
    {
        QFETCH(QString, meanwhile);
        WorkflowWorkspaceWidgetOptions o{lab()};
        o.initialWorkflowData = graphOf("held", {node("hold", "lab.hold", "only", {{"value", 1}})}, {});
        active = 0;
        held = true;
        WorkflowWorkspaceWidget e{o};
        const auto release{qScopeGuard([&] { held = false; })};
        show(e);
        QPushButton* run{e.findChild<QPushButton*>("run")};
        QPushButton* settings{e.findChild<QPushButton*>("runSettingsButton")};
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        run->setFocus();
        QTest::keyClick(run, Qt::Key_Space);
        QTRY_COMPARE_WITH_TIMEOUT(active.load(), 1, 5000);
        QCOMPARE(QApplication::focusWidget(), run);
        QTest::keyClick(run, Qt::Key_Space);
        QCOMPARE(run->text(), "Cancelling…");
        QVERIFY(!run->isEnabled());
        if (meanwhile == "tab" || meanwhile == "back")
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Tab);
        if (meanwhile == "back")
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Backtab);
        if (meanwhile == "settings")
            QTest::keyClick(settings, Qt::Key_Space);
        QWidget* chosen{QApplication::focusWidget()};
        QVERIFY(chosen && chosen != run);
        held = false;
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QCOMPARE(run->text(), "Run pipeline");
        QCOMPARE(QApplication::focusWidget(), meanwhile.isEmpty() ? run : chosen);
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

    void removingInactiveGraphsKeepsTheActiveRunAndDraft()
    {
        const QString file{profile()};
        WorkflowWorkspaceWidgetOptions options{lab()};
        options.autosaveFile = file;
        options.initialWorkflowData =
            twoGraphs(graphOf("held", {node("hold", "lab.hold", "only", {{"value", 7}})}, {}));
        auto graphs = options.initialWorkflowData["graphs"].toArray();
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
        Method method{reentrant("offset", "Add offset", {{"value", {}, Number{7}}}, offset)};
        method.execution.threadLimit = 4;
        o.registry.add(numberStep("context.source", "Context source", {}, {method}));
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
        // The line under each card is red for the failure, grey for the skipped step and green for the
        // branch that completed.
        auto failed{[](QColor c) { return c.red() > 200 && c.green() < 175 && c.blue() < 155; }};
        QWidget* c{canvas(e)};
        const QPoint worked{statusLine(1)};
        const QPoint bad{statusLine(2)};
        const QPoint after{statusLine(3)};
        setDarkCanvasPalette(c);
        QVERIFY(painted(c, worked, settled) && !painted(c, worked, failed) && !painted(c, worked, muted));
        QVERIFY(painted(c, bad, failed) && !painted(c, bad, muted));
        QVERIFY(painted(c, after, muted) && !painted(c, after, failed) && !painted(c, after, settled));

        setLightCanvasPalette(c);
        QCOMPARE(lineOnLight(c, worked), "green");
        QCOMPARE(lineOnLight(c, bad), "red");
        QCOMPARE(lineOnLight(c, after), "grey");
        // The inspector gives the reason for the selected step.
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, tree->visualItemRect(tree->topLevelItem(3)).center());
        QCOMPARE(e.workspace()["selection"].toString(), "after");
        QVERIFY(shows(e, "skipped\nUpstream step failed."));
    }

    void cancelledStepIsPaintedGrey()
    {
        WorkflowWorkspaceWidgetOptions o{lab()};
        o.initialWorkflowData = graphOf(
            "stopped",
            {node("tally", "lab.tally", "only", {{"value", 7}}), node("slow", "lab.slow", "only", {{"factor", 3}})},
            {wire("tally", "number", "slow")});
        held = true;
        WorkflowWorkspaceWidget e{o};
        const auto release{qScopeGuard([&] { held = false; })};
        show(e);
        QSignalSpy done{&e, &WorkflowWorkspaceWidget::finished};
        e.start();
        QVERIFY(reaches(e, "slow", "running"));
        e.cancel();
        held = false;
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QCOMPARE(report(e.lastRun(), "tally")["status"].toString(), "complete");
        QCOMPARE(report(e.lastRun(), "slow")["status"].toString(), "cancelled");

        QWidget* c{canvas(e)};
        const QPoint complete{statusLine(0)};
        const QPoint cancelled{statusLine(1)};
        setDarkCanvasPalette(c);
        QVERIFY(painted(c, complete, settled) && !painted(c, complete, muted));
        QVERIFY(painted(c, cancelled, muted) && !painted(c, cancelled, settled));
        setLightCanvasPalette(c);
        QCOMPARE(lineOnLight(c, complete), "green");
        QCOMPARE(lineOnLight(c, cancelled), "grey");
    }

    void severalOutputs()
    {
        WorkflowWorkspaceWidgetOptions o{lab()};
        Object positions{{"source", Object{{"x", 20}, {"y", 20}}},
                         {"split", Object{{"x", 240}, {"y", 20}}},
                         {"hi", Object{{"x", 480}, {"y", 20}}},
                         {"lo", Object{{"x", 480}, {"y", 160}}}};
        Object graph{
            graphOf("fan",
                    {node("source", "number.source", "constant", {{"value", 7}}), node("split", "lab.split", "only"),
                     node("hi", "number.scale", "multiply-native", {{"factor", 3}}),
                     node("lo", "number.scale", "multiply-native", {{"factor", 3}})},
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
        // The split card lists its outputs as declared: low, then high.
        const QPoint low{425, 78};
        const QPoint high{425, 99};
        const QPoint hiInput{483, 78};
        const QPoint loInput{483, 218};
        const QPoint highWire{441, 99};
        auto wired{[&](QString port, QString to)
                   { return e.activeGraph()["edges"].toArray().contains(wire("split", port, to)); }};
        QVERIFY(!wirePainted(c, highWire));
        // The pointer drags the upper port to one consumer.
        drag(c, low, loInput);
        QVERIFY(wired("low", "lo"));
        QCOMPARE(e.activeGraph()["edges"].toArray().size(), 2);
        // The keyboard takes the lower port to the other: six parts in is split.high, two more is hi.number.
        for (int i{0}; i < 6; ++i)
            QTest::keyClick(c, Qt::Key_Tab);
        QTest::keyClick(c, Qt::Key_Space);
        QVERIFY(banner(e).contains("Choose a compatible input."));
        QTest::keyClick(c, Qt::Key_Tab);
        QTest::keyClick(c, Qt::Key_Tab);
        QTest::keyClick(c, Qt::Key_Return);
        QVERIFY(wired("high", "hi"));
        QCOMPARE(e.activeGraph()["edges"].toArray().size(), 3);
        QCOMPARE(e.workspace()["selection"].toString(), "hi");
        QVERIFY(wirePainted(c, highWire)); // the wire leaves the lower port
        QVERIFY(run->isEnabled());
        // Each wire is one undoable edit. Clicking the lower port and then the input connects them again.
        Object complete{e.activeGraph()};
        e.undo();
        QVERIFY(!wired("high", "hi") && wired("low", "lo"));
        QVERIFY(!wirePainted(c, highWire));
        QTest::mouseClick(c, Qt::LeftButton, {}, high);
        QTest::mouseClick(c, Qt::LeftButton, {}, hiInput);
        QCOMPARE(e.activeGraph(), complete);
        // The whole card selects its step, the second port row included.
        QTest::mouseClick(c, Qt::LeftButton, {}, QPoint(300, 112));
        QCOMPARE(e.workspace()["selection"].toString(), "split");
        // The run delivers both values, each to its consumer.
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
        QCOMPARE(e.lastRun()["phase"].toString(), "complete");
        QCOMPARE(e.lastRun()["values"].toObject()["split"].toObject(), Object({{"low", 6}, {"high", 8}}));
        QCOMPARE(output(e, "split").toInt(), 6);
        QCOMPARE(output(e, "lo").toInt(), 18);
        QCOMPARE(output(e, "hi").toInt(), 24);
        // The inspector lists each port of the selected step, and one value for a single output.
        QVERIFY(shows(e, "complete\nlow · 6\nhigh · 8"));
        QTest::mouseClick(c, Qt::LeftButton, {}, QPoint(500, 30));
        QCOMPARE(e.workspace()["selection"].toString(), "hi");
        QVERIFY(shows(e, "complete · 24"));
        // Its source chooser offers both ports of the split step by name.
        QComboBox* input{combo(e, "number input")};
        QVERIFY(input);
        QCOMPARE(items(input),
                 QStringList({"Disconnected", "source.number", "split · low", "split · high", "lo.number"}));
        QCOMPARE(input->currentText(), "split · high");
        int other{input->findText("split · low")};
        input->setCurrentIndex(other);
        emit input->activated(other);
        QVERIFY(wired("low", "hi") && wired("low", "lo") && !wired("high", "hi"));
        QVERIFY(e.lastRun().isEmpty());
        e.undo();
        QCOMPARE(e.activeGraph(), complete);
        input = combo(e, "number input");
        QVERIFY(input);
        QCOMPARE(input->currentText(), "split · high");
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
};

static const TestArea<RunTests> area{"runs"};
#include "runs.moc"
