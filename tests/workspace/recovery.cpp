#include "support.h"
#include <smartflow/project.h>
#include <smartflow/workspaceData.h>
#include <QtWidgets>

using namespace smartflow;

/// @brief The recovery file: restoring, saving and refusing to overwrite.
class RecoveryTests final : public WorkspaceTest
{
    Q_OBJECT

  private slots:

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
        Object future{{"projectVersion", 3}, {"autosaveRevision", "later"}};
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
        const QJsonDocument other{sourceGraph("other", 7)};
        const QByteArray versionless{other.toJson(QJsonDocument::Compact)};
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

    void unchangedVersionlessRecoveryGainsARevision()
    {
        const QString path{profile()};
        const Object saved{readFile(QString(FIXTURES) + "/reference-edited.json")};
        QVERIFY(!saved.contains("autosaveRevision"));
        writeFile(path, saved);
        WorkflowWorkspaceWidget e{opts(path)};
        show(e);
        QCOMPARE(e.workspace(), readWorkspace(saved, false));
        QTest::keyClick(canvas(e), Qt::Key_Left);
        const Object stored{readFile(path)};
        QVERIFY(!stored.value("autosaveRevision").toString().isEmpty());
        QCOMPARE(workspaceOf(stored), e.workspace());
    }

    void startupRecoveryWarningSurvivesLiveUpdates()
    {
        const QString path{profile()};
        const Object unsupported{{"projectVersion", 3}};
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

    void recoveryOfAWorkspaceIsSavedAsAProject()
    {
        QString file{profile()};
        Object saved{readFile(QString(FIXTURES) + "/reference-edited.json")};
        Object expected{readWorkspace(saved, false)};
        saved["autosaveRevision"] = "earlier";
        writeFile(file, saved);
        WorkflowWorkspaceWidget e{opts(file)};
        show(e);
        QVERIFY(!banner(e).contains("restore"));
        QCOMPARE(e.workspace(), expected);
        QCOMPARE(graphIds(e.project()), QStringList{"near-side-comparison"});
        QVERIFY(!e.project().contains("autosaveRevision"));
        QTest::keyClick(canvas(e), Qt::Key_Left);
        QVERIFY(!banner(e).contains("Another window"));
        Object disk{readFile(file)};
        QCOMPARE(disk["projectVersion"].toInt(), 2);
        QVERIFY(!disk.contains("workspaceVersion"));
        QVERIFY(disk["autosaveRevision"].toString() != "earlier");
        QCOMPARE(workspaceOf(readProject(disk, false)), e.workspace());
        Object moved{expected};
        auto view{moved["viewport"].toObject()};
        view["x"] = view["x"].toDouble() + 45;
        moved["viewport"] = view;
        QCOMPARE(e.workspace(), moved);
    }
};

static const TestArea<RecoveryTests> area{"recovery"};
#include "recovery.moc"
