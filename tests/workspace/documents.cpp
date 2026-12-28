#include "support.h"
#include <smartflow/graphData.h>
#include <smartflow/project.h>
#include <smartflow/validation.h>
#include <smartflow/workspaceData.h>
#include <QLockFile>
#include <QScopeGuard>
#include <QTextDocument>
#include <QtWidgets>

using namespace smartflow;

/// @brief Files, the graphs of a project, menus and undo.
class DocumentTests final : public WorkspaceTest
{
    Q_OBJECT

    // The title of the panel around a control, or the name of the toolbar or the Use panel. A divider has its own name.
    static QString placeOf(const QWidget* control)
    {
        QString place{control->accessibleName()};
        for (const QWidget* parent{control->parentWidget()}; parent; parent = parent->parentWidget())
            if (parent->objectName() == "panel")
                place = parent->findChild<QLabel*>("panelTitle")->text();
            else if (parent->objectName() == "usePanel" || parent->objectName() == "workspaceWidgetHeader")
                place = parent->objectName();
        return place;
    }

  private slots:

    void hostOpenNotification()
    {
        WorkflowWorkspaceWidget editor{opts()};
        QVERIFY(editor.metaObject()->indexOfSignal("workspaceChanged(QJsonObject)") >= 0);
        QVERIFY(editor.metaObject()->indexOfSignal("documentOpened(QString,quint64)") >= 0);
    }

    void fileOpenPublishesPath_data()
    {
        QTest::addColumn<QString>("format");
        QTest::newRow("graph") << QString{"graph"};
        QTest::newRow("workspace") << QString{"workspace"};
        QTest::newRow("project") << QString{"project"};
    }

    void fileOpenPublishesPath()
    {
        QFETCH(QString, format);
        WorkflowWorkspaceWidgetOptions options{opts()};
        options.initialWorkflowData = sourceGraph("same", 7);
        WorkflowWorkspaceWidget e{std::move(options)};
        show(e);
        const Object graph{sourceGraph("same", 9)};
        Object fileData{graph};
        if (format == "workspace")
            fileData = workspaceFor(graph);
        else if (format == "project")
            fileData = projectForFile(readProject(graph));
        const QString path{tmp.filePath(format + ".json")};
        writeFile(path, fileData);

        QAction* open{entry(e.findChild<QPushButton*>("fileButton")->menu(), "Open…")};
        QVERIFY(open);
        QStringList notifications;
        QList<Object> openedGraphs;
        connect(&e, &WorkflowWorkspaceWidget::documentOpened, &e,
                [&](const QString& file)
                {
                    notifications.append(file);
                    openedGraphs.append(e.activeGraph());
                });
        connect(&e, &WorkflowWorkspaceWidget::workspaceChanged, &e, [&] { notifications.append("workspaceChanged"); });
        chooseFile(path);
        open->trigger();
        QCOMPARE(e.activeGraph(), graph);
        QCOMPARE(notifications, (QStringList{path, "workspaceChanged"}));
        QCOMPARE(openedGraphs, QList<Object>{graph});

        // Opening the exact same document is still an accepted file Open.
        notifications.clear();
        chooseFile(path);
        open->trigger();
        QCOMPARE(notifications, QStringList{path});
        QCOMPARE(openedGraphs, (QList<Object>{graph, graph}));
    }

    void fileOpenKeepsRunLogStartedByHost_data()
    {
        QTest::addColumn<QString>("graphId");
        QTest::newRow("same-graph-id") << QString{"before"};
        QTest::newRow("different-graph-id") << QString{"after"};
    }

    void fileOpenKeepsRunLogStartedByHost()
    {
        QFETCH(QString, graphId);
        WorkflowWorkspaceWidgetOptions options{opts()};
        options.initialWorkflowData = sourceGraph("before", 7);
        WorkflowWorkspaceWidget e{std::move(options)};
        show(e);
        QVERIFY(e.lastRun().isEmpty());
        const Object graph{sourceGraph(graphId, 9)};
        const QString path{tmp.filePath("host-start.json")};
        writeFile(path, projectForFile(readProject(graph)));

        QPushButton* logButton{e.findChild<QPushButton*>("logButton")};
        const QTableView* logTable{e.findChild<QTableView*>("logRows")};
        QVERIFY(logButton && logTable);
        logButton->click();
        const QAbstractItemModel* log{logTable->model()};
        QAction* open{entry(e.findChild<QPushButton*>("fileButton")->menu(), "Open…")};
        QVERIFY(open);
        QSignalSpy finished{&e, &WorkflowWorkspaceWidget::finished};
        QPersistentModelIndex started;
        connect(&e, &WorkflowWorkspaceWidget::documentOpened, &e,
                [&]
                {
                    e.start();
                    for (int row{0}; row < log->rowCount(); ++row)
                    {
                        const QModelIndex entry{log->index(row, 4)};
                        if (entry.data() == "Run started")
                            started = entry;
                    }
                    QVERIFY(started.isValid());
                });
        chooseFile(path);
        open->trigger();
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(e.lastRun().value("graph").toObject(), graph);
        QCOMPARE(output(e, "source"), QJsonValue{9});
        QVERIFY2(started.isValid(), "Refreshing the opened document reset the host's run log.");
        QCOMPARE(started.data().toString(), "Run started");

        QStringList messages;
        bool stepLogged{false};
        for (int row{0}; row < log->rowCount(); ++row)
        {
            const QString message{log->index(row, 4).data().toString()};
            messages.append(message);
            if (log->index(row, 2).data() == "Step" && log->index(row, 3).data() == "source")
                stepLogged = true;
        }
        QCOMPARE(messages.count("Run started"), 1);
        QVERIFY(stepLogged);
        QCOMPARE(messages.count("Run complete"), 1);
        QVERIFY(messages.indexOf("Run started") < messages.indexOf("Run complete"));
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
        auto nodes = imported["nodes"].toArray();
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
        QVERIFY(exportWorkspace && open && saveProject && action("Export run diagnostics…"));
        QSignalSpy opened{&e, &WorkflowWorkspaceWidget::documentOpened};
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
        QCOMPARE(saved["projectVersion"].toInt(), 2);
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
        opened.clear();
        // An unreadable choice leaves the project as it was.
        QString broken{tmp.filePath("broken.json")};
        writeFile(broken, Object{{"projectVersion", 1}, {"id", "broken"}, {"graphs", Array{}}});
        choose(broken);
        open->trigger();
        QCOMPARE(e.project(), saved);
        QVERIFY(banner(e).contains("1–64 graphs"));
        QCOMPARE(opened.size(), 0);
        QTimer::singleShot(80,
                           []
                           {
                               auto dialog{qobject_cast<QFileDialog*>(QApplication::activeModalWidget())};
                               QVERIFY(dialog);
                               dialog->reject();
                           });
        open->trigger();
        QCOMPARE(opened.size(), 0);
        QCOMPARE(e.project(), saved);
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
        QCOMPARE(opened.size(), 0);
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

    void manyIssuesLeaveRoomForTheCanvas()
    {
        const WorkflowWorkspaceWidgetOptions options{opts()};
        Array steps;
        for (int i{0}; i < 40; ++i)
            steps.append(node(QString("step-%1").arg(i), "number.scale", "multiply-native", {{"factor", 2}}));
        const Object unwired{graphOf("unwired", steps, {})};
        const QStringList issues{validate(unwired, options.registry)};
        QCOMPARE(issues.size(), 40);
        const QString all{issues.join("\n")};
        const QString summary{issues.mid(0, 3).join("\n") + "\n…and 37 more issues"};
        const auto tooltipText{[](const QLabel& label)
                               {
                                   QTextDocument tooltip;
                                   tooltip.setHtml(label.toolTip());
                                   return tooltip.toPlainText();
                               }};
        WorkflowWorkspaceWidget e{options};
        e.resize(1080, 720);
        e.show();
        QSignalSpy diagnostics{&e, &WorkflowWorkspaceWidget::diagnostic};
        QVERIFY(e.loadDocument(unwired));
        QCoreApplication::processEvents();
        QCOMPARE(e.size(), QSize(1080, 720));
        QVERIFY2(canvas(e)->height() >= 200, qPrintable(QString::number(canvas(e)->height())));
        // The host hears about every issue. A person reads the rest in the tooltip, also with an assistive tool.
        QCOMPARE(diagnostics.size(), 1);
        QCOMPARE(diagnostics.last().first().toString(), all);
        QLabel* shown{e.findChild<QLabel*>("banner")};
        QVERIFY(shown);
        QCOMPARE(shown->text(), summary);
        QVERIFY(tooltipText(*shown).contains(issues.last()));
        QCOMPARE(shown->accessibleDescription(), all);
        // Use mode explains the same with the same words.
        e.setUseMode(true);
        QLabel* explained{e.findChild<QLabel*>("useIssue")};
        QVERIFY(explained);
        QCOMPARE(explained->text(), "This graph cannot run yet.\n" + summary);
        QVERIFY(tooltipText(*explained).contains(issues.last()));
        QCOMPARE(explained->accessibleDescription(), "This graph cannot run yet.\n" + all);
        // A refusal replaces the list, and a graph that can run shows nothing.
        QVERIFY(!e.addGraph({}));
        QVERIFY(!shown->text().contains("step-0"));
        QVERIFY(!shown->toolTip().contains("step-0"));
        QVERIFY(!shown->accessibleDescription().contains("step-0"));
        e.undo();
        QVERIFY(shown->isHidden() && explained->isHidden());
        QVERIFY(explained->toolTip().isEmpty());
        QCOMPARE(explained->accessibleDescription(), QString());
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
        QVERIFY(!e.loadDocument(Object{{"projectVersion", 3}, {"id", "later"}, {"graphs", Array{first}}}));
        QCOMPARE(e.project(), before);
        QCOMPARE(projects.size(), 0);
        QCOMPARE(workspaceChanges.size(), 0);
        QCOMPARE(checkedGraph(e), "number-scale");
        QVERIFY(e.loadDocument(readFile(QString(FIXTURES) + "/../../examples/number.project.json")));
        QVERIFY(graphMenu->isVisible());
        QCOMPARE(listedGraphs(e).size(), 1);
        QCOMPARE(graphIds(e.project()), QStringList{"number-scale"});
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
        QVERIFY(banner(workspaceWidget).contains("Register a step with a method"));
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

    void compactHeaderMenusAndSettings()
    {
        WorkflowWorkspaceWidgetOptions o{lab()};
        const QString longId{"graph-" + QString(74, 'x')};
        o.initialWorkflowData = twoGraphs(sourceGraph(longId, 7));
        o.presets.insert("Nine", sourceGraph("preset", 9));
        WorkflowWorkspaceWidget e{o};
        show(e);
        QWidget* header{e.findChild<QWidget*>("workspaceWidgetHeader")};
        QPushButton* file{e.findChild<QPushButton*>("fileButton")};
        QPushButton* graph{e.findChild<QPushButton*>("graphButton")};
        QComboBox* selector{e.findChild<QComboBox*>("modeSelector")};
        QLabel* status{e.findChild<QLabel*>("status")};
        QPushButton* log{e.findChild<QPushButton*>("logButton")};
        QPushButton* settings{e.findChild<QPushButton*>("runSettingsButton")};
        QWidget* popup{e.findChild<QWidget*>("runSettingsPanel")};
        QPushButton* run{e.findChild<QPushButton*>("run")};
        QComboBox* mode{e.findChild<QComboBox*>("executionMode")};
        QSpinBox* threads{e.findChild<QSpinBox*>("threadCount")};
        QCheckBox* live{e.findChild<QCheckBox*>("liveUpdates")};
        QVERIFY(header && file && graph && selector && status && log && settings && popup && run && mode && threads &&
                live);
        for (QLabel* label : header->findChildren<QLabel*>(QString(), Qt::FindDirectChildrenOnly))
        {
            QVERIFY(label->pixmap().isNull());
            QVERIFY(label->text() != "SmartFlow");
        }
        QVERIFY(!e.findChild<QComboBox*>("graphSelector"));
        QVERIFY(!e.findChild<QPushButton*>("componentsButton"));
        QCOMPARE(e.findChildren<QComboBox*>("executionMode").size(), 1);
        QCOMPARE(e.findChildren<QSpinBox*>("threadCount").size(), 1);
        QCOMPARE(e.findChildren<QCheckBox*>("liveUpdates").size(), 1);
        QVERIFY(!popup->isVisible() && !mode->isVisible());
        QCOMPARE(graph->accessibleName(), "Graph");
        QVERIFY(graph->toolTip().contains(longId));
        QCOMPARE(checkedGraph(e), longId);
        const int minimumWidth{header->minimumSizeHint().width()};
        const auto padding{[](QPushButton* button) {
            return button->width() - button->fontMetrics().size(Qt::TextShowMnemonic, button->text()).width();
        }};
        auto fits{[&]
                  {
                      header->layout()->activate();
                      QCOMPARE(header->minimumSizeHint().width(), minimumWidth);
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
                      QCOMPARE(file->x(), header->layout()->contentsMargins().left());
                      QVERIFY(file->geometry().right() < graph->x());
                      QVERIFY(graph->geometry().right() < selector->x());
                      QVERIFY(selector->geometry().right() < status->x());
                      QVERIFY(status->geometry().right() < log->x());
                      QCOMPARE(status->toolTip(), status->text());
                      QVERIFY(log->geometry().right() < settings->x());
                      QCOMPARE(padding(log), padding(settings));
                      QVERIFY(settings->geometry().right() < run->x());
                      QCOMPARE(run->geometry().right(),
                               header->rect().right() - header->layout()->contentsMargins().right());
                  }};
        for (int width : {1000, 1440})
        {
            e.resize(width, 940);
            QCoreApplication::processEvents();
            QCOMPARE(e.width(), width);
            fits();
        }
        file->setFocus();
        for (QWidget* next : QList<QWidget*>{graph, selector, log, settings, run})
        {
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Tab);
            QCOMPARE(QApplication::focusWidget(), next);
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
        e.activateWindow();
        QTRY_COMPARE(QApplication::activeWindow(), &e);
        QCOMPARE(QApplication::focusWidget(), settings);
        openSettings(e);
        threads->setFocus();
        threads->selectAll();
        QTest::keyClicks(threads, "5");
        // A popup dismissal commits an unfinished spinbox edit exactly once.
        popup->hide();
        QTRY_COMPARE(e.executionOptions().maxThreads, 5);
        QTRY_COMPARE(e.focusWidget(), settings);
        e.activateWindow();
        QTRY_COMPARE(QApplication::activeWindow(), &e);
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

    // The toolbar keeps the button labels and an identifiable run status visible as space runs out.
    void narrowToolbarKeepsButtonsAndStatus_data()
    {
        QTest::addColumn<double>("fontSize"); // times the usual one
        QTest::newRow("larger font") << 1.5;
        // Without the fonts of the system, as in CTest, each letter is a wide box. Only a smaller font then leaves
        // room for a window of 820 pixels.
        QTest::newRow("smaller font") << .7;
    }

    void narrowToolbarKeepsButtonsAndStatus()
    {
        QFETCH(double, fontSize);
        const QFont usual{QApplication::font()};
        const auto restoreFont{qScopeGuard([&] { QApplication::setFont(usual); })};
        WorkflowWorkspaceWidgetOptions o{lab()};
        o.initialWorkflowData = graphOf("held", {node("hold", "lab.hold", "only", {{"value", 1}})}, {});
        active = 0;
        held = true;
        QFont other{usual};
        other.setPointSizeF(fontSize * usual.pointSizeF());
        QApplication::setFont(other);
        WorkflowWorkspaceWidget e{o};
        const auto release{qScopeGuard([&] { held = false; })};
        e.show();
        QWidget* header{e.findChild<QWidget*>("workspaceWidgetHeader")};
        QLabel* status{e.findChild<QLabel*>("status")};
        const auto fits{[&](const QString& text)
                        {
                            QCOMPARE(status->text(), text);
                            QCOMPARE(status->toolTip(), text);
                            for (int width : {1500, 1200, 820, 1})
                            {
                                e.resize(width, 680);
                                QCoreApplication::processEvents();
                                const int narrowest{e.minimumSizeHint().width()};
                                QVERIFY(narrowest <= 820 || fontSize > 1);
                                QCOMPARE(e.width(), qMax(width, narrowest));
                                const QWidget* before{e.findChild<QWidget*>("modeSelector")};
                                int end{0};
                                for (const char* name : {"fileButton", "graphButton", "modeSelector", "status",
                                                         "logButton", "runSettingsButton", "run"})
                                {
                                    const QWidget* control{e.findChild<QWidget*>(name)};
                                    QVERIFY2(control && control->isVisible() && control->x() >= end &&
                                                 header->rect().contains(control->geometry()),
                                             name);
                                    end = control->geometry().right() + 1;
                                    const auto* button{qobject_cast<const QPushButton*>(control)};
                                    if (button && qstrcmp(name, "graphButton")) // which shortens its own text
                                        QVERIFY2(button->width() >= button->sizeHint().width(), name);
                                }
                                // The status is cut only when no free room is left before it.
                                const QFontMetrics metrics{status->fontMetrics()};
                                QVERIFY(status->width() >= metrics.horizontalAdvance("Pipeline…"));
                                QVERIFY(status->width() >= metrics.horizontalAdvance(text) ||
                                        status->x() - before->geometry().right() < 16);
                            }
                        }};
        fits("Ready");
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(active.load(), 1, 5000);
        QTRY_COMPARE(status->text(), "Pipeline running… 0/1 step");
        fits("Pipeline running… 0/1 step");
        e.cancel();
        fits("Cancelling…");
        held = false;
        QTRY_COMPARE_WITH_TIMEOUT(status->text(), "Pipeline cancelled.", 5000);
        fits("Pipeline cancelled.");
    }

    // Nothing in the workspace keeps asking for a layout, a repaint or a call when nothing changes.
    void idleWorkspaceStaysQuiet()
    {
        struct EventCounter final : QObject
        {
            const QWidget& workspaceWidget;
            int toolbarLayouts{0};
            int requests{0};

            explicit EventCounter(const QWidget& workspaceWidget) : workspaceWidget(workspaceWidget)
            {
                qApp->installEventFilter(this);
            }

            bool eventFilter(QObject* receiver, QEvent* event) override
            {
                const auto* widget{qobject_cast<const QWidget*>(receiver)};
                if (widget && (widget == &workspaceWidget || workspaceWidget.isAncestorOf(widget)))
                    switch (event->type())
                    {
                    case QEvent::LayoutRequest:
                        toolbarLayouts += widget->objectName() == "workspaceWidgetHeader";
                        [[fallthrough]];
                    case QEvent::UpdateRequest:
                    case QEvent::MetaCall:
                    case QEvent::Timer:
                        ++requests;
                        break;
                    default:
                        break;
                    }
                return false;
            }
        };

        WorkflowWorkspaceWidgetOptions o{lab()};
        o.initialWorkflowData = graphOf("held", {node("hold", "lab.hold", "only", {{"value", 1}})}, {});
        active = 0;
        held = true;
        WorkflowWorkspaceWidget e{o};
        const auto release{qScopeGuard([&] { held = false; })};
        show(e);
        EventCounter counter{e};
        QPushButton* log{e.findChild<QPushButton*>("logButton")};
        const auto settles{[&](const char* change)
                           {
                               log->setFocus(); // in a text field the cursor would blink
                               counter.toolbarLayouts = 0;
                               QTest::qWait(200);
                               QVERIFY2(counter.toolbarLayouts <= 4, change);
                               counter.requests = 0;
                               QTest::qWait(100);
                               QVERIFY2(counter.requests == 0, change);
                           }};
        settles("open");
        for (int width : {1800, 820, 1})
        {
            e.resize(width, 680);
            settles("width");
        }
        e.start();
        QTRY_COMPARE_WITH_TIMEOUT(active.load(), 1, 5000);
        settles("run");
        held = false;
        QTRY_COMPARE_WITH_TIMEOUT(e.findChild<QLabel*>("status")->text(), "Pipeline complete.", 5000);
        settles("result");
        log->click();
        settles("log");
        e.setUseMode(true);
        settles("Use mode");
    }

    // Tab goes from panel to panel as they are on screen, and through each one from its header down.
    void tabFollowsTheScreen()
    {
        WorkflowWorkspaceWidget e{opts()};
        show(e);
        const auto places{[&]
                          {
                              QStringList passed;
                              int above{0};
                              for (QWidget* stop : tabStops(e))
                              {
                                  const QString place{placeOf(stop)};
                                  const int top{stop->mapTo(&e, QPoint()).y()};
                                  if (passed.isEmpty() || passed.last() != place)
                                      passed << place;
                                  else if (top + stop->height() <= above)
                                      passed << QString("up to %1").arg(stop->accessibleName());
                                  above = top;
                              }
                              return passed;
                          }};
        const QStringList atStart{"workspaceWidgetHeader", "Pipeline graph", "Viewer",     "Execution Gantt",
                                  "Step inspector",        "Resize columns", "Resize rows"};
        QCOMPARE(places(), atStart);
        QVERIFY(e.selectNode("source")); // the inspector gets new fields
        QCoreApplication::processEvents();
        QCOMPARE(places(), atStart);

        QComboBox* viewer{combo(e, "Viewer display")};
        emit viewer->activated(viewer->findData("inspector"));
        const QStringList swapped{
            "workspaceWidgetHeader", "Pipeline graph", "Step inspector", "Execution Gantt", "Viewer",
            "Resize columns",        "Resize rows"};
        QCOMPARE(places(), swapped);
        for (QToolButton* close : e.findChildren<QToolButton*>("close"))
            if (close->accessibleName() == "Close Execution Gantt panel")
                close->click();
        const QStringList closed{"workspaceWidgetHeader", "Pipeline graph", "Step inspector", "Viewer",
                                 "Resize columns",        "Resize rows"};
        QCOMPARE(places(), closed);
        e.setUseMode(true);
        e.setUseMode(false);
        QCOMPARE(places(), closed);

        QPushButton* run{e.findChild<QPushButton*>("run")};
        run->setFocus();
        QTest::keyClick(run, Qt::Key_Tab);
        QCOMPARE(QApplication::focusWidget(), combo(e, "Pipeline graph display"));
    }

    void tabPassesTheViewerOfAHost_data()
    {
        QTest::addColumn<QString>("kind");
        QTest::addColumn<QStringList>("stops"); // of the Viewer, in the order of the host
        const QStringList fields{"first", "third", "second"};
        QTest::newRow("fields") << QString{"fields"} << fields;
        QTest::newRow("made in the window of the host") << QString{"window"} << fields;
        QTest::newRow("tab widget") << QString{"tabs"} << QStringList{"qt_tabwidget_tabbar"} + fields;
        QTest::newRow("composite with a focus proxy") << QString{"proxy"} << fields;
        QTest::newRow("viewport older than its view") << QString{"graphics"} << QStringList{"view"};
    }

    void tabPassesTheViewerOfAHost()
    {
        QFETCH(QString, kind);
        QFETCH(QStringList, stops);
        QWidget window;
        const auto withFields{[](QWidget* page)
                              {
                                  auto layout{new QVBoxLayout(page)};
                                  for (const char* name : {"first", "second", "third"})
                                  {
                                      auto field{new QLineEdit};
                                      field->setObjectName(name);
                                      layout->addWidget(field);
                                  }
                                  QWidget::setTabOrder(page->findChild<QWidget*>("first"),
                                                       page->findChild<QWidget*>("third"));
                                  return page;
                              }};
        WorkflowWorkspaceWidgetOptions o{opts()};
        if (kind == "tabs")
        {
            auto tabs{new QTabWidget};
            tabs->addTab(withFields(new QWidget), "Page");
            o.viewer = tabs;
        }
        else if (kind == "graphics")
        {
            auto viewport{new QWidget};
            auto view{new QGraphicsView};
            view->setObjectName("view");
            view->setViewport(viewport);
            o.viewer = view;
        }
        else
            o.viewer = withFields(new QWidget{kind == "window" ? &window : nullptr});
        if (kind == "proxy")
            o.viewer->setFocusProxy(o.viewer->findChild<QWidget*>("first"));
        const QWidget* viewer{o.viewer};
        auto e{new WorkflowWorkspaceWidget(o, &window)};
        auto layout{new QVBoxLayout(&window)};
        layout->addWidget(e);
        window.resize(1440, 940);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));

        // The panels in the order in which this key reaches them, and the controls of the Viewer.
        const auto walk{[&](Qt::Key key)
                        {
                            QStringList panels;
                            QStringList inViewer;
                            const char* start{key == Qt::Key_Tab ? "run" : "fileButton"};
                            e->findChild<QWidget*>(start)->setFocus();
                            for (int i{0}; i < 100; ++i)
                            {
                                QTest::keyClick(QApplication::focusWidget(), key);
                                const QWidget* stop{QApplication::focusWidget()};
                                const QString place{placeOf(stop)};
                                if (place == "workspaceWidgetHeader")
                                    return panels + inViewer;
                                if (panels.isEmpty() || panels.last() != place)
                                    panels << place;
                                if (viewer == stop || viewer->isAncestorOf(stop))
                                    inViewer << stop->objectName();
                            }
                            return QStringList{"Tab does not come back"} + panels + inViewer;
                        }};
        const auto passes{[&](QStringList panels)
                          {
                              panels << "Resize columns"
                                     << "Resize rows";
                              QCOMPARE(walk(Qt::Key_Tab), panels + stops);
                              std::reverse(panels.begin(), panels.end());
                              QStringList back{stops};
                              std::reverse(back.begin(), back.end());
                              QCOMPARE(walk(Qt::Key_Backtab), panels + back);
                          }};
        passes({"Pipeline graph", "Viewer", "Execution Gantt", "Step inspector"});
        QComboBox* display{combo(*e, "Viewer display")};
        emit display->activated(display->findData("inspector"));
        passes({"Pipeline graph", "Step inspector", "Execution Gantt", "Viewer"});
        emit display->activated(display->findData("graph"));
        passes({"Viewer", "Step inspector", "Execution Gantt", "Pipeline graph"});
    }

    void fullGraphRefusesAnotherNode()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        Array nodes;
        for (int i{0}; i < 64; ++i)
            nodes.append(node(QString("n%1").arg(i), "number.source", "constant", {{"value", i}}));
        o.initialWorkflowData = graphOf("full", nodes, {});
        WorkflowWorkspaceWidget e{o};
        show(e);
        QPushButton* add{button(e, "Add node")};
        QComboBox* choices{add->parentWidget()->findChild<QComboBox*>()};
        choices->setCurrentText("Number source");
        add->click();
        QCOMPARE(banner(e), "The graph already has 64 nodes.");
        QCOMPARE(e.activeGraph()["nodes"].toArray().size(), 64);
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
        QVERIFY(!e.addGraph(Object{{"schemaVersion", graphSchemaVersion}, {"id", "empty"}}));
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

    void graphAndWorkspaceSnapshotsFollowTheProject()
    {
        WorkflowWorkspaceWidget e{opts()};
        show(e);
        const Object first{e.activeGraph()};
        QVERIFY(e.loadDocument(twoGraphs(first)));
        const Object originalProject{e.project()};
        const Object originalWorkspace{e.workspace()};
        const auto originalPanels = originalWorkspace.value("panels").toArray();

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
};

static const TestArea<DocumentTests> area{"documents"};
#include "documents.moc"
