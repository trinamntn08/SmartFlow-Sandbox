#include "support.h"
#include "../../src/workspace/ui/workspaceViewerPanel.h"
#include <smartflow/component.h>
#include <smartflow/project.h>
#include <smartflow/workspaceData.h>
#include <QScopeGuard>
#include <QSignalBlocker>
#include <QtWidgets>
#include <chrono>
#include <memory>
#include <thread>

using namespace smartflow;

/// @brief Host slots that edit, block signals or delete the editor.
class HostLifetimeTests final : public WorkspaceTest
{
    Q_OBJECT

    struct TrackingViewer final : QWidget, NodePortViewer
    {
        int refreshes{0};
        std::function<void()> refreshed;

        void displayNodePort(const ViewerDisplay&) override
        {
            ++refreshes;
            // The host can delete this Viewer in its callback.
            if (const std::function<void()> react{refreshed})
                react();
        }
    };

  private slots:

    void nestedFileOpenPublishesThePathOfEachAcceptedDocument_data()
    {
        QTest::addColumn<bool>("checkRefresh");
        QTest::addColumn<bool>("identical");
        QTest::newRow("latest-path") << false << false;
        QTest::newRow("viewer-refresh") << true << false;
        QTest::newRow("identical-reopen-refresh") << true << true;
    }

    void nestedFileOpenPublishesThePathOfEachAcceptedDocument()
    {
        QFETCH(bool, checkRefresh);
        QFETCH(bool, identical);

        WorkflowWorkspaceWidgetOptions options{opts()};
        auto* viewer{new TrackingViewer};
        options.viewer = viewer;
        WorkflowWorkspaceWidget e{std::move(options)};
        show(e);
        const Object first{sourceGraph("same", 7)};
        const Object second{sourceGraph("same", identical ? 7 : 9)};
        const QString firstPath{tmp.filePath("first/workflow.json")};
        const QString secondPath{tmp.filePath("second/workflow.json")};
        QVERIFY(QDir().mkpath(QFileInfo(firstPath).absolutePath()));
        QVERIFY(QDir().mkpath(QFileInfo(secondPath).absolutePath()));
        writeFile(firstPath, first);
        writeFile(secondPath, second);
        QAction* open{entry(e.findChild<QPushButton*>("fileButton")->menu(), "Open…")};
        QVERIFY(open);

        QStringList opened;
        QList<Object> snapshots;
        connect(&e, &WorkflowWorkspaceWidget::workspaceChanged, &e,
                [&](const Object& workspace) { snapshots.append(workspace.value("graph").toObject()); });
        connect(&e, &WorkflowWorkspaceWidget::documentOpened, &e,
                [&](const QString& path)
                {
                    opened.append(path);
                    if (path == firstPath)
                    {
                        QCOMPARE(e.activeGraph(), first);
                        chooseFile(secondPath);
                        open->trigger();
                    }
                    else
                    {
                        QCOMPARE(path, secondPath);
                        QCOMPARE(e.activeGraph(), second);
                    }
                });

        // A later receiver gets the nested delivery while the earlier Open is suspended.
        QString rememberedPath;
        quint64 rememberedSequence{0};
        int notifications{0};
        connect(&e, &WorkflowWorkspaceWidget::documentOpened, &e,
                [&](const QString& path, quint64 sequence)
                {
                    ++notifications;
                    if (sequence >= rememberedSequence)
                    {
                        rememberedSequence = sequence;
                        rememberedPath = path;
                    }
                });

        viewer->refreshes = 0;
        chooseFile(firstPath);
        open->trigger();
        QCOMPARE(opened, (QStringList{firstPath, secondPath}));
        QCOMPARE(snapshots, QList<Object>{second});
        QCOMPARE(e.activeGraph(), second);
        QCOMPARE(notifications, 2);
        if (checkRefresh)
            QCOMPARE(viewer->refreshes, 1);
        else
            QCOMPARE(rememberedPath, secondPath);

        // A subsequent programmatic load does not retain either file's origin.
        QVERIFY(e.loadDocument(first));
        QCOMPARE(opened, (QStringList{firstPath, secondPath}));
        QCOMPARE(notifications, 2);
    }

    void nestedProgrammaticLoadSupersedesFileRefresh_data()
    {
        QTest::addColumn<QString>("format");
        QTest::newRow("graph") << QString{"graph"};
        QTest::newRow("identical") << QString{"identical"};
        QTest::newRow("project") << QString{"project"};
    }

    void nestedProgrammaticLoadSupersedesFileRefresh()
    {
        QFETCH(QString, format);
        WorkflowWorkspaceWidgetOptions options{opts()};
        auto* viewer{new TrackingViewer};
        options.viewer = viewer;
        WorkflowWorkspaceWidget e{std::move(options)};
        show(e);
        const Object fromFile{sourceGraph("same", 7)};
        const Object replacement{sourceGraph("same", format == "identical" ? 7 : 9)};
        const Object load{format == "project" ? projectForFile(readProject(replacement)) : replacement};
        const QString path{tmp.filePath("programmatic-replacement.json")};
        writeFile(path, fromFile);
        QAction* open{entry(e.findChild<QPushButton*>("fileButton")->menu(), "Open…")};
        QVERIFY(open);
        QSignalSpy opened{&e, &WorkflowWorkspaceWidget::documentOpened};
        connect(&e, &WorkflowWorkspaceWidget::documentOpened, &e,
                [&](const QString&)
                {
                    QCOMPARE(e.activeGraph(), fromFile);
                    QVERIFY(e.loadDocument(load));
                });

        viewer->refreshes = 0;
        chooseFile(path);
        open->trigger();
        QCOMPARE(e.activeGraph(), replacement);
        QCOMPARE(opened.size(), 1);
        QCOMPARE(opened.first().first().toString(), path);
        QCOMPARE(viewer->refreshes, 1);
    }

    void fileOpenRefreshesDocumentAfterNestedSelection()
    {
        WorkflowWorkspaceWidget e{opts()};
        show(e);
        const Object replacement{
            graphOf("replacement",
                    {node("source", "number.source", "constant"), node("chosen", "number.source", "constant")}, {})};
        const QString path{tmp.filePath("selection-on-open.json")};
        writeFile(path, replacement);
        QAction* open{entry(e.findChild<QPushButton*>("fileButton")->menu(), "Open…")};
        QVERIFY(open);
        QPushButton* graphButton{e.findChild<QPushButton*>("graphButton")};
        QVERIFY(graphButton);
        QVERIFY(!graphButton->text().contains("replacement"));
        connect(&e, &WorkflowWorkspaceWidget::documentOpened, &e,
                [&](const QString&) { QVERIFY(e.selectNode("chosen")); });
        chooseFile(path);
        open->trigger();
        QCOMPARE(e.activeGraph(), replacement);
        QCOMPARE(e.workspace().value("selection").toString(), "chosen");
        QVERIFY(graphButton->text().contains("replacement"));
    }

    void hostCanDeleteWorkspaceWidgetOnFileOpen()
    {
        auto e{std::make_unique<WorkflowWorkspaceWidget>(opts())};
        show(*e);
        const Object replacement{sourceGraph("replacement", 9)};
        const QString path{tmp.filePath("close-on-open.json")};
        writeFile(path, replacement);
        QAction* open{entry(e->findChild<QPushButton*>("fileButton")->menu(), "Open…")};
        QVERIFY(open);

        QSignalSpy workspaces{e.get(), &WorkflowWorkspaceWidget::workspaceChanged};
        connect(e.get(), &WorkflowWorkspaceWidget::documentOpened, this,
                [&](const QString& opened)
                {
                    QCOMPARE(opened, path);
                    QCOMPARE(e->activeGraph(), replacement);
                    e.reset();
                });
        chooseFile(path);
        open->trigger();
        QVERIFY(!e);
        QCOMPARE(workspaces.size(), 0);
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
            connect(e.get(), &WorkflowWorkspaceWidget::projectChanged, this, closeWorkspaceWidget,
                    Qt::DirectConnection);
        else if (signal == "workspace")
            connect(e.get(), &WorkflowWorkspaceWidget::workspaceChanged, this, closeWorkspaceWidget,
                    Qt::DirectConnection);
        else if (signal == "selection")
            connect(e.get(), &WorkflowWorkspaceWidget::selectionChanged, this, closeWorkspaceWidget,
                    Qt::DirectConnection);
        else if (signal == "use-mode")
            connect(e.get(), &WorkflowWorkspaceWidget::useModeChanged, this, closeWorkspaceWidget,
                    Qt::DirectConnection);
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
            connect(workspaceWidget.get(), &WorkflowWorkspaceWidget::selectionChanged, this, closeWorkspaceWidget,
                    Qt::DirectConnection);
        else if (interaction == "invalid-drop")
            connect(workspaceWidget.get(), &WorkflowWorkspaceWidget::diagnostic, this, closeWorkspaceWidget,
                    Qt::DirectConnection);
        else
            connect(workspaceWidget.get(), &WorkflowWorkspaceWidget::workspaceChanged, this, closeWorkspaceWidget,
                    Qt::DirectConnection);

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
            connect(workspaceWidget.get(), &WorkflowWorkspaceWidget::workspaceChanged, this, closeWorkspaceWidget,
                    Qt::DirectConnection);
        }
        else
            connect(workspaceWidget.get(), &WorkflowWorkspaceWidget::diagnostic, this, closeWorkspaceWidget,
                    Qt::DirectConnection);
        QVERIFY(QMetaObject::invokeMethod(dialog->findChild<QDialogButtonBox*>(), "accepted", Qt::DirectConnection));
        QVERIFY(!workspaceWidget);
        QVERIFY(!dialog);
    }

    void hostCanDeleteEditorDuringMenuDialog_data()
    {
        QTest::addColumn<QString>("menu");
        QTest::addColumn<QString>("label");
        QTest::addColumn<QString>("dialog");
        const QString listed{"Scale twice (scale-twice v1)"};
        const QList<QStringList> rows{
            {"open", "", "Open…", "QFileDialog"},
            {"save-project", "", "Save project…", "QFileDialog"},
            {"export-workspace", "", "Export workspace JSON…", "QFileDialog"},
            {"export-diagnostics", "", "Export run diagnostics…", "QFileDialog"},
            {"import-graph", "workflowMenu", "Import graph JSON…", "QFileDialog"},
            {"export-preset", "workflowMenu", "Export graph JSON…", "QFileDialog"},
            {"export-unnamed", "workflowMenu", "Export graph JSON…", "QInputDialog"},
            {"import-component", "componentsMenu", "Import component…", "QFileDialog"},
            {"export-component", "componentExport", listed, "QFileDialog"},
            {"remove-component", "componentRemove", listed, "QMessageBox"},
            {"new-graph", "graphMenu", "New graph…", "QInputDialog"},
            {"remove-graph", "graphMenu", "Remove graph", "QMessageBox"},
        };
        for (const QStringList& row : rows)
            QTest::newRow(qPrintable(row[0])) << row[1] << row[2] << row[3];
    }

    // The host closes the editor while a dialog of its menus waits for an answer.
    void hostCanDeleteEditorDuringMenuDialog()
    {
        QFETCH(QString, menu);
        QFETCH(QString, label);
        QFETCH(QString, dialog);
        WorkflowWorkspaceWidgetOptions options{opts()};
        const auto graph{options.initialWorkflowData["graph"].toObject()};
        options.initialWorkflowData = twoGraphs(graph);
        if (QByteArray(QTest::currentDataTag()) == "export-preset")
            options.presets.insert("Number", graph);
        auto editor{std::make_unique<WorkflowWorkspaceWidget>(std::move(options))};
        show(*editor);
        QVERIFY(editor->addComponent(readFile(example("scale-twice.component.json"))));
        QMenu* owner{menu.isEmpty() ? editor->findChild<QPushButton*>("fileButton")->menu()
                                    : editor->findChild<QMenu*>(menu)};
        QAction* action{entry(owner, label)};
        QVERIFY(action);
        QString opened;
        QTimer dismiss;
        dismiss.setSingleShot(true);
        connect(&dismiss, &QTimer::timeout, this,
                [&]
                {
                    QWidget* shown{QApplication::activeModalWidget()};
                    if (shown)
                        opened = shown->metaObject()->className();
                    editor.reset();
                });
        dismiss.start(80);
        action->trigger();
        QVERIFY(!editor);
        QCOMPARE(opened, dialog);
    }

    void hostCanDeleteWorkspaceWidgetDuringClick_data()
    {
        QTest::addColumn<QString>("label");
        QTest::addColumn<bool>("useMode");
        QTest::newRow("undo") << QString{"Undo"} << false;
        QTest::newRow("redo") << QString{"Redo"} << false;
        QTest::newRow("use-undo") << QString{"Undo"} << true;
        QTest::newRow("use-redo") << QString{"Redo"} << true;
        QTest::newRow("run") << QString{"Run pipeline"} << false;
        QTest::newRow("cancel") << QString{"Cancel pipeline"} << false;
        QTest::newRow("remove-component") << QString{"Scale twice (scale-twice v1)"} << false;
    }

    // The host is called before the click has returned: Run and Cancel refresh its Viewer, and the others
    // change the project.
    void hostCanDeleteWorkspaceWidgetDuringClick()
    {
        QFETCH(QString, label);
        QFETCH(bool, useMode);
        const bool removal{label.startsWith("Scale twice")};
        WorkflowWorkspaceWidgetOptions options{opts()};
        options.initialWorkflowData = readFile(example("component.project.json"));
        auto* viewer{new TrackingViewer};
        options.viewer = viewer;
        auto workspaceWidget{std::make_unique<WorkflowWorkspaceWidget>(std::move(options))};
        show(*workspaceWidget);
        setParam(*workspaceWidget, "first-factor", "4");
        workspaceWidget->setUseMode(useMode);
        if (label == "Redo")
            workspaceWidget->undo();
        if (label == "Cancel pipeline")
            workspaceWidget->start();
        if (removal) // only a component that no graph uses can be removed
            QVERIFY(workspaceWidget->loadDocument(sourceGraph("plain", 7)));

        const auto closeWorkspaceWidget{[&] { workspaceWidget.reset(); }};
        if (label.endsWith("pipeline"))
            viewer->refreshed = closeWorkspaceWidget;
        else
            connect(workspaceWidget.get(), &WorkflowWorkspaceWidget::projectChanged, this, closeWorkspaceWidget,
                    Qt::DirectConnection);
        if (removal)
        {
            QAction* remove{libraryAction(*workspaceWidget, "componentRemove", label)};
            QVERIFY(remove);
            answer(QMessageBox::Yes);
            remove->trigger();
        }
        else
            for (QPushButton* candidate : workspaceWidget->findChildren<QPushButton*>())
                if (candidate->isVisible() && candidate->text() == label)
                {
                    candidate->click();
                    break;
                }
        QVERIFY(!workspaceWidget);
    }

    void hostCanDeleteOrReloadWorkspaceWidgetDuringChoice_data()
    {
        QTest::addColumn<QString>("selector");
        QTest::addColumn<QString>("way");
        QTest::addColumn<QString>("answered"); // the notification in which the host acts
        QTest::addColumn<bool>("reloads");     // the host opens another document instead of deleting the workspace
        const auto add{[](const char* selector, const char* way, const char* answered, bool reloads = false)
                       {
                           QTest::addRow("%s by %s, %s%s", selector, way, answered, reloads ? ", reload" : "")
                               << QString{selector} << QString{way} << QString{answered} << reloads;
                       }};
        for (const char* selector : {"modeSelector", "useTool", "useOutput", "selector"})
            for (const char* way : {"mouse", "key", "api"})
                add(selector, way, "project");
        // Another schedule cancels the run, which refreshes the Viewer.
        for (const char* way : {"mouse", "key", "api"})
            add("executionMode", way, "viewer");
        for (const char* way : {"key", "api"})
            add("threadCount", way, "viewer");
        for (const char* way : {"mouse", "key"})
            for (const char* answered : {"project", "selection"})
                add("ganttRows", way, answered);
        // Another document brings new controls to the Use panel and the inspector.
        for (const bool reloads : {false, true})
        {
            for (const char* way : {"mouse", "key", "api"})
                add("use-on", way, "project", reloads);
            for (const char* way : {"key", "leave"})
                add("use-level", way, "project", reloads);
            // The inspector stays as it is when a choice is refused.
            for (const char* way : {"mouse", "key"})
                add("Method", way, "diagnostic", reloads);
            add("number input", "mouse", "diagnostic", reloads);
            add("param-factor", "key", "diagnostic", reloads);
        }
    }

    // These controls still use themselves after they have announced a choice.
    void hostCanDeleteOrReloadWorkspaceWidgetDuringChoice()
    {
        QFETCH(QString, selector);
        QFETCH(QString, way);
        QFETCH(QString, answered);
        QFETCH(bool, reloads);
        WorkflowWorkspaceWidgetOptions options{lab()};
        const auto tune{[](const Invocation& c) { return c.params.value("level"); }};
        const QList<Parameter> parameters{{"on", {}, Toggle{}}, {"level", {}, Number{1}}};
        options.registry.add(
            numberStep("lab.tuned", "Tuned number", {}, {reentrant("only", "Tune", parameters, tune)}));
        const Array outputs{Object{{"id", "low"}, {"node", "split"}, {"port", "low"}},
                            Object{{"id", "high"}, {"node", "split"}, {"port", "high"}}};
        const Object definition{{"componentVersion", 1},
                                {"id", "pair"},
                                {"version", 1},
                                {"title", "Pair"},
                                {"graph", graphOf("body",
                                                  {node("source", "lab.tuned", "only", {{"on", false}, {"level", 7}}),
                                                   node("split", "lab.split", "only")},
                                                  {wire("source", "number", "split")})},
                                {"inputs", Array{}},
                                {"outputs", outputs},
                                {"controls", Array{Object{{"id", "on"}, {"node", "source"}, {"param", "on"}},
                                                   Object{{"id", "level"}, {"node", "source"}, {"param", "level"}}}}};
        options.initialWorkflowData = graphOf(
            "tools", {instanceNode(definition, "a"), instanceNode(definition, "b"), node("hold", "lab.hold", "only")},
            {});
        if (answered == "diagnostic")
        {
            const Object scale{node("scale", "number.scale", "multiply-native", {{"factor", 3}})};
            Array nodes{node("gone", "lab.unknown", "only"), scale};
            if (selector != "number input")
                nodes.append(scale); // no edit of a node whose ID occurs twice
            const Object graph{graphOf("refused", nodes, {wire("gone", "number", "scale")})};
            options.initialWorkflowData = Object{{"workspaceVersion", 1}, {"graph", graph}, {"selection", "scale"}};
        }
        auto* viewer{new TrackingViewer};
        options.viewer = viewer;
        options.execution = {ExecutionOptions::Parallel, 4};
        auto workspaceWidget{std::make_unique<WorkflowWorkspaceWidget>(std::move(options))};
        show(*workspaceWidget);
        workspaceWidget->setUseMode(selector.startsWith("use"));
        QCoreApplication::processEvents(); // shows the controls of the tool
        const bool scheduling{selector == "executionMode" || selector == "threadCount"};
        if (scheduling)
        {
            openSettings(*workspaceWidget);
            active = 0;
            held = true;
            workspaceWidget->start();
            QTRY_COMPARE_WITH_TIMEOUT(active.load(), 1, 5000);
            QCoreApplication::processEvents();
        }
        if (selector == "ganttRows")
        {
            workspaceWidget->start();
            QTRY_COMPARE_WITH_TIMEOUT(workspaceWidget->lastRun().value("phase").toString(), "complete", 5000);
        }
        const auto release{qScopeGuard([&] { held = false; })};
        QWidget* named{workspaceWidget->findChild<QWidget*>(selector)};
        const QPointer<QWidget> control{named ? named : combo(*workspaceWidget, selector)};
        QVERIFY(control && control->isVisible());
        auto* box{qobject_cast<QComboBox*>(control)};
        auto* threads{qobject_cast<QSpinBox*>(control)};
        auto* tree{qobject_cast<QTreeWidget*>(control)};
        auto* check{qobject_cast<QCheckBox*>(control)};
        auto* field{qobject_cast<QLineEdit*>(control)};
        const bool unavailable{box && box->currentText().startsWith("Unavailable")}; // chosen once more
        const int choice{unavailable ? box->currentIndex() : box && box->currentIndex() == 0 ? 1 : 0};
        bool responded{false};
        bool outlived{false};
        const auto respond{[&]
                           {
                               if (std::exchange(responded, true))
                                   return; // the other document is announced too
                               held = false;
                               if (!reloads)
                                   workspaceWidget.reset();
                               QEventLoop message; // such as that of a message box
                               QTimer::singleShot(0, &message,
                                                  [&]
                                                  {
                                                      if (reloads)
                                                          workspaceWidget->loadDocument(sourceGraph("other", 5));
                                                      QTimer::singleShot(0, &message, &QEventLoop::quit);
                                                  });
                               message.exec();
                               outlived = control && !control->isVisible();
                           }};
        if (answered == "viewer")
            viewer->refreshed = respond;
        else if (answered == "project")
            connect(workspaceWidget.get(), &WorkflowWorkspaceWidget::projectChanged, this, respond,
                    Qt::DirectConnection);
        else if (answered == "selection")
            connect(workspaceWidget.get(), &WorkflowWorkspaceWidget::selectionChanged, this, respond,
                    Qt::DirectConnection);
        else
            connect(workspaceWidget.get(), &WorkflowWorkspaceWidget::diagnostic, this, respond, Qt::DirectConnection);
        if (tree)
        {
            QTreeWidgetItem* row{tree->topLevelItem(tree->topLevelItemCount() - 1)};
            if (way == "mouse")
                QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, tree->visualItemRect(row).center());
            else
            {
                tree->setCurrentItem(row, 0, QItemSelectionModel::NoUpdate);
                QTest::keyClick(tree, Qt::Key_Return);
            }
        }
        else if (check && way == "mouse")
            QTest::mouseClick(check, Qt::LeftButton, {}, {8, check->height() / 2});
        else if (check && way == "key")
            QTest::keyClick(check, Qt::Key_Space);
        else if (check)
            check->toggle();
        else if (field)
        {
            field->setText("5");
            field->setModified(true);
            QFocusEvent leaving{QEvent::FocusOut, Qt::MouseFocusReason};
            if (way == "leave")
                QCoreApplication::sendEvent(field, &leaving);
            else
                QTest::keyClick(field, Qt::Key_Return);
        }
        else if (way == "mouse")
        {
            const bool animated{QApplication::isEffectEnabled(Qt::UI_AnimateCombo)};
            QApplication::setEffectEnabled(Qt::UI_AnimateCombo, false); // the list has to be there at once
            const auto restore{
                qScopeGuard([animated] { QApplication::setEffectEnabled(Qt::UI_AnimateCombo, animated); })};
            box->showPopup();
            QAbstractItemView* list{box->view()};
            QTest::mouseClick(list->viewport(), Qt::LeftButton, {},
                              list->visualRect(box->model()->index(choice, 0)).topLeft() + QPoint(4, 4));
        }
        else if (way == "key")
            QTest::keyClick(control, choice ? Qt::Key_Down : threads ? Qt::Key_Up : Qt::Key_Home);
        else if (threads)
            threads->setValue(5);
        else if (selector == "selector")
            emit box->activated(choice);
        else
            box->setCurrentIndex(choice);
        QCOMPARE(bool{workspaceWidget}, reloads);
        QVERIFY(outlived);
        QTRY_VERIFY(!control);
        if (reloads)
            QCOMPARE(workspaceWidget->findChild<QPushButton*>("graphButton")->toolTip(), "Active graph: other");
    }

    // The settings of a run are a popup. Qt gives the focus back to the host while the popup is deleted, when the
    // toolbar is already gone. A build that checks for freed memory shows whether the toolbar still follows it.
    void focusReturnsToTheHostWhenTheWorkspaceWidgetCloses()
    {
        QWidget window;
        auto layout{new QVBoxLayout(&window)};
        auto field{new QLineEdit};
        layout->addWidget(field);
        auto workspaceWidget{std::make_unique<WorkflowWorkspaceWidget>(opts())};
        layout->addWidget(workspaceWidget.get());
        window.resize(1440, 940);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        field->setFocus();
        workspaceWidget->findChild<QPushButton*>("runSettingsButton")->click();
        QTRY_COMPARE(QApplication::focusWidget(), workspaceWidget->findChild<QWidget*>("executionMode"));
        workspaceWidget.reset();
        QTRY_COMPARE(QApplication::focusWidget(), field);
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
            connect(workspaceWidget.get(), &WorkflowWorkspaceWidget::progress, this, closeWorkspaceWidget,
                    Qt::DirectConnection);
        else
            connect(workspaceWidget.get(), &WorkflowWorkspaceWidget::finished, this, closeWorkspaceWidget,
                    Qt::DirectConnection);
        workspaceWidget->start();
        QTRY_VERIFY_WITH_TIMEOUT(!workspaceWidget, 5000);
    }

    void hostViewerCanDeleteWorkspaceWidgetOnOutput()
    {
        struct ClosingViewer final : QWidget, NodePortViewer
        {
            std::function<void(QJsonValue)> closeOnOutput;

            void displayNodePort(const ViewerDisplay& view) override
            {
                if (view.value.isUndefined() || !closeOnOutput)
                    return;
                // The workspace owns this Viewer. Copy the callable before it deletes both widgets.
                const std::function<void(QJsonValue)> close{closeOnOutput};
                close(view.value);
            }
        };

        WorkflowWorkspaceWidgetOptions options{opts()};
        options.initialWorkflowData =
            Object{{"workspaceVersion", 1}, {"graph", sourceGraph("run", 7)}, {"selection", "source"}};
        auto* viewer{new ClosingViewer};
        const QPointer<QWidget> viewerLifetime{viewer};
        options.viewer = viewer;
        auto workspaceWidget{std::make_unique<WorkflowWorkspaceWidget>(std::move(options))};
        QJsonValue displayed;
        viewer->closeOnOutput = [&](QJsonValue value)
        {
            displayed = value;
            workspaceWidget.reset();
        };
        workspaceWidget->start();
        QTRY_VERIFY_WITH_TIMEOUT(!workspaceWidget, 5000);
        QVERIFY(!viewerLifetime);
        QCOMPARE(displayed, QJsonValue{7});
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
};

static const TestArea<HostLifetimeTests> area{"hostLifetime"};
#include "hostLifetime.moc"
