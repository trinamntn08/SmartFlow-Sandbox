// The editor's state layer without any widget: startup, saving and graph edits.
#include "../src/workspace/graphEdits.h"
#include "../src/workspace/workspaceState.h"
#include "../src/workspace/workspaceView.h"
#include <smartflow/componentStorage.h>
#include <smartflow/graphData.h>
#include <smartflow/project.h>
#include <smartflow/workspaceData.h>
#include <QAbstractItemModel>
#include <QFile>
#include <QLoggingCategory>
#include <QPointer>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QUuid>
#include <functional>
#include <stdexcept>
#include <utility>
using namespace smartflow;

/// @brief Collects what workspaces send to their logging category while it exists.
class WorkspaceMessages
{
  public:
    // One test records 2000 issues, which would hide everything else in the test output.
    static void hide()
    {
        QLoggingCategory::setFilterRules("smartflow.workspace=false");
    }

    explicit WorkspaceMessages(const QString& rules = "smartflow.workspace.info=true")
    {
        active = this;
        QLoggingCategory::setFilterRules(rules);
        before = qInstallMessageHandler(receive);
    }

    ~WorkspaceMessages()
    {
        qInstallMessageHandler(before);
        hide();
        active = nullptr;
    }

    Q_DISABLE_COPY_MOVE(WorkspaceMessages)

    QList<QtMsgType> types;
    QStringList texts;
    std::function<void()> received;

  private:
    static void receive(QtMsgType type, const QMessageLogContext& context, const QString& text)
    {
        if (qstrcmp(context.category, "smartflow.workspace") != 0)
            return active->before(type, context, text);
        active->types << type;
        active->texts << text;
        if (active->received)
            active->received();
    }

    static inline WorkspaceMessages* active{nullptr};
    QtMessageHandler before;
};

class WorkspaceStateTests : public QObject
{
    Q_OBJECT
    QTemporaryDir tmp;

    static Step numberStep(QString id, QString title, QList<Port> inputs, Method method)
    {
        Step step;
        step.id = id;
        step.title = title;
        step.inputs = inputs;
        step.outputs = {{"number", "number@1"}};
        step.methods = {method};
        return step;
    }

    static WorkspaceStartup startup(QString recoveryFile = {})
    {
        WorkspaceStartup options;
        const auto constant{[](const Invocation& call) { return call.params.value("value"); }};
        const auto multiply{[](const Invocation& call) {
            return call.inputs.value("number").toDouble() * call.params.value("factor").toDouble();
        }};
        options.registry.add(numberStep("number.source", "Number source", {},
                                        {"constant", "Constant", {{"value", {}, Number{7}}}, constant}));
        options.registry.add(numberStep("number.scale", "Scale number", {{"number", "number@1"}},
                                        {"multiply", "Multiply", {{"factor", {}, Number{3}}}, multiply}));
        options.workflowData = numbers("start");
        options.autosaveFile = recoveryFile;
        return options;
    }

    static Object node(QString id, QString stepType, QString method, Object params = {})
    {
        return {{"id", id}, {"stepType", ref(stepType)}, {"algorithm", ref(method)}, {"params", params}};
    }

    static Object numbers(QString id)
    {
        return {{"schemaVersion", graphSchemaVersion},
                {"id", id},
                {"nodes", Array{node("source", "number.source", "constant", {{"value", 7}}),
                                node("scale", "number.scale", "multiply", {{"factor", 3}})}},
                {"edges", Array{Object{{"from", endpoint("source", "number")}, {"to", endpoint("scale", "number")}}}}};
    }

    static Object scaleComponent()
    {
        return {{"componentVersion", 1},
                {"id", "twice"},
                {"version", 1},
                {"title", "Scale component"},
                {"graph", numbers("body")},
                {"inputs", Array{}},
                {"outputs", Array{Object{{"id", "number"}, {"node", "scale"}, {"port", "number"}}}},
                {"controls", Array{}}};
    }

    static Object componentGraph(const Object& component)
    {
        return {{"schemaVersion", graphSchemaVersion},
                {"id", "outer"},
                {"nodes", Array{instanceNode(component, "tool")}},
                {"edges", Array{}}};
    }

    QString path() const
    {
        return tmp.filePath(QUuid::createUuid().toString(QUuid::WithoutBraces) + ".json");
    }

    static QByteArray bytes(const QString& file)
    {
        QFile saved{file};
        return saved.open(QIODevice::ReadOnly) ? saved.readAll() : QByteArray{};
    }

    static QStringList column(const QAbstractItemModel& log, int index, int role = Qt::DisplayRole)
    {
        QStringList values;
        for (int row{0}; row < log.rowCount(); ++row)
            values << log.index(row, index).data(role).toString();
        return values;
    }

    static WorkspaceStartup customSource(Operation operation)
    {
        WorkspaceStartup options{startup()};
        options.registry.add(numberStep("custom", "Custom", {}, {"run", "Run", {}, std::move(operation)}));
        options.workflowData = graph_edits::replaceNode(options.workflowData, node("source", "custom", "run"));
        return options;
    }

  private slots:

    void initTestCase()
    {
        WorkspaceMessages::hide();
    }

    void logTracksRunsAndScopedSteps()
    {
        WorkspaceStartup options{startup()};
        options.workflowData = componentGraph(scaleComponent());
        options.execution = {ExecutionOptions::Parallel, 2};
        WorkspaceState state{std::move(options)};
        state.viewsReady(state.restore());
        QAbstractItemModel* log{state.findChild<QAbstractItemModel*>("workspaceLog")};
        QVERIFY(log);
        QCOMPARE(log->rowCount(), 0);
        QStringList headers;
        for (int i{0}; i < log->columnCount(); ++i)
            headers << log->headerData(i, Qt::Horizontal).toString();
        QCOMPARE(headers, QStringList({"Time", "Level", "Category", "Node", "Message"}));
        connect(log, &QAbstractItemModel::rowsInserted, this,
                [&] { QCOMPARE(QThread::currentThread(), state.thread()); });
        QSignalSpy finished{&state, &WorkspaceState::finished};
        state.execution.start();
        QCOMPARE(log->rowCount(), 1);
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(column(*log, 2), QStringList({"Run", "Step", "Step", "Step", "Step", "Run"}));
        QCOMPARE(column(*log, 3).count("tool.source"), 2);
        QCOMPARE(column(*log, 3).count("tool.scale"), 2);
        QCOMPARE(column(*log, 1).count("Info"), 6);
        QVERIFY(!column(*log, 0).contains(QString{}));
        const auto id{state.execution.report().value("id").toString()};
        QVERIFY(!id.isEmpty());
        for (int row{0}; row < log->rowCount(); ++row)
        {
            const LogEntry& item{state.log.entry(row)};
            QCOMPARE(item.runId, id);
            QCOMPARE(item.graphId, "outer");
            QVERIFY(item.timestamp.isValid());
            if (item.category == "Step")
                QCOMPARE(item.instanceId, "tool");
        }
        state.execution.start();
        QTRY_COMPARE(finished.size(), 2);
        QCOMPARE(column(*log, 2).count("Run"), 4);
        QCOMPARE(column(*log, 4).filter("reused", Qt::CaseInsensitive).size(), 2);
        state.editing.requestSelection("tool");
        QVERIFY(log->rowCount() > 0);
        QVERIFY(state.editing.load(state.activeGraph()));
        QCOMPARE(log->rowCount(), 0);
    }

    void logRetainsOnlyNewIssuesInThisWorkspace()
    {
        WorkspaceState state{startup()};
        WorkspaceState other{startup()};
        QAbstractItemModel* log{state.findChild<QAbstractItemModel*>("workspaceLog")};
        QAbstractItemModel* independent{other.findChild<QAbstractItemModel*>("workspaceLog")};
        QVERIFY(log && independent);
        state.viewsReady({"Recovery warning", {}});
        state.editing.connectPorts({}, endpoint("scale", "number"), {});
        state.reportValidation();
        state.execution.start();
        QCOMPARE(column(*log, 2), QStringList({"Recovery", "Workspace"}));
        state.refuse("Invalid edit");
        state.refuse("Invalid edit");
        QCOMPARE(log->rowCount(), 3);
        QStringList issues;
        for (int i{0}; i < 2010; ++i)
            issues << QString("Issue %1").arg(i);
        QSignalSpy inserted{log, &QAbstractItemModel::rowsInserted};
        state.showIssues(issues);
        QCOMPARE(inserted.size(), 1);
        QCOMPARE(log->rowCount(), 2000);
        QCOMPARE(log->index(0, 4).data().toString(), QString("Issue 10"));
        state.showIssues(issues);
        QCOMPARE(inserted.size(), 1);
        state.showIssue(QString(100000, 'x'));
        QCOMPARE(log->rowCount(), 2000);
        QCOMPARE(log->index(0, 4).data().toString(), QString("Issue 11"));
        QVERIFY(log->index(1999, 4).data().toString().size() <= 256);
        QVERIFY(log->index(1999, 4).data(Qt::AccessibleDescriptionRole).toString().size() <= 8192);
        QCOMPARE(independent->rowCount(), 0);
    }

    void logRecordsFailuresAndSkipsOnce()
    {
        const QString traceback{QStringLiteral("Traceback\n  line 42\nValueError: \u03b1 <bad>")};
        WorkspaceState state{customSource(
            [traceback](const Invocation& call) -> int
            {
                call.publish("preview-secret");
                call.progress(.25);
                call.progress(.75);
                throw std::runtime_error(traceback.toStdString());
            })};
        state.viewsReady(state.restore());
        QAbstractItemModel* log{state.findChild<QAbstractItemModel*>("workspaceLog")};
        QVERIFY(log);
        state.execution.setInputContext({{"data", "context-secret"}});
        QSignalSpy finished{&state, &WorkspaceState::finished};
        state.execution.start();
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(column(*log, 2), QStringList({"Run", "Step", "Step", "Step", "Run"}));
        // The failure precedes the steps it caused to be skipped, even when the keys sort the other way.
        QCOMPARE(column(*log, 3), QStringList({"", "source", "source", "scale", ""}));
        const QStringList details{column(*log, 4, Qt::AccessibleDescriptionRole)};
        QCOMPARE(details.filter(traceback).size(), 1);
        QCOMPARE(log->index(2, 1).data().toString(), QString("Error"));
        QCOMPARE(details.at(2), traceback);
        QCOMPARE(details.at(3), QString("Upstream step failed."));
        QVERIFY(details.filter("secret").isEmpty());
        QVERIFY(column(*log, 4).filter("secret").isEmpty());
    }

    void logClearsDuringProgressAndRecordsCancellation()
    {
        WorkspaceState state{customSource(
            [](const Invocation& call)
            {
                call.progress(.5);
                while (!call.cancelled())
                    QThread::msleep(1);
                return 7;
            })};
        state.viewsReady(state.restore());
        QAbstractItemModel* log{state.findChild<QAbstractItemModel*>("workspaceLog")};
        QVERIFY(log);
        QSignalSpy finished{&state, &WorkspaceState::finished};
        state.execution.start();
        QTRY_COMPARE(log->rowCount(), 2);
        const quint64 sequence{state.log.entry(1).sequence};
        QVERIFY(QMetaObject::invokeMethod(log, "clear"));
        QCOMPARE(log->rowCount(), 0);
        state.execution.cancel();
        QTRY_COMPARE(finished.size(), 1);
        QVERIFY(state.log.entry(0).sequence > sequence);
        QCOMPARE(column(*log, 2).count("Run"), 2);
        QCOMPARE(column(*log, 3).count("source"), 1);
        QVERIFY(column(*log, 4).last().contains("cancelled", Qt::CaseInsensitive));
    }

    void logReportsInFlightRunInvalidationOnce()
    {
        WorkspaceState state{startup()};
        state.viewsReady(state.restore());
        state.execution.start();
        state.execution.setInputContext({{"changed", true}});
        QCOMPARE(state.log.rowCount(), 2);
        QVERIFY(state.log.entry(1).message.contains("cancelled"));
        state.execution.start();
        QSignalSpy finished{&state, &WorkspaceState::finished};
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(column(state.log, 2).count("Run"), 4);
        QCOMPARE(column(state.log, 4).filter("cancelled").size(), 1);
    }

    void successfulRunReachesTheMessageHandler()
    {
        const WorkspaceMessages messages;
        WorkspaceStartup options{startup()};
        options.workflowData = componentGraph(scaleComponent());
        WorkspaceState state{std::move(options)};
        state.viewsReady(state.restore());
        QSignalSpy finished{&state, &WorkspaceState::finished};
        state.execution.start();
        QCOMPARE(messages.texts, QStringList{"Run started (graph outer)"});
        QTRY_COMPARE(finished.size(), 1);
        const QString run{"graph outer, run " + state.execution.report().value("id").toString()};
        QCOMPARE(
            messages.texts,
            QStringList({"Run started (graph outer)", "Step running (" + run + ", node tool.source, instance tool)",
                         "Step complete (" + run + ", node tool.source, instance tool)",
                         "Step running (" + run + ", node tool.scale, instance tool)",
                         "Step complete (" + run + ", node tool.scale, instance tool)", "Run complete (" + run + ")"}));
        QCOMPARE(messages.types, QList<QtMsgType>(6, QtInfoMsg));
        QCOMPARE(state.log.rowCount(), 6);

        // Neither the user's Clear nor another document is an event.
        state.log.clear();
        QVERIFY(state.editing.load(numbers("other")));
        QCOMPARE(messages.texts.size(), 6);
    }

    void failedRunSendsItsTraceback()
    {
        const QString traceback{
            QStringLiteral("Traceback\n  line 42\nValueError: \u03b1 is 100% \"bad\", not %1 or %s")};
        const auto fail{[traceback](const Invocation& call) -> int
                        {
                            call.publish("preview-secret");
                            throw std::runtime_error(traceback.toStdString());
                        }};
        WorkspaceMessages messages;
        WorkspaceState state{customSource(fail)};
        state.viewsReady(state.restore());
        state.execution.setInputContext({{"data", "context-secret"}});
        QSignalSpy finished{&state, &WorkspaceState::finished};
        state.execution.start();
        QTRY_COMPARE(finished.size(), 1);
        const QString run{"graph start, run " + state.execution.report().value("id").toString()};
        QCOMPARE(messages.texts, QStringList({"Run started (graph start)", "Step running (" + run + ", node source)",
                                              "Step failed (" + run + ", node source)\n" + traceback,
                                              "Step skipped (" + run + ", node scale)\nUpstream step failed.",
                                              "Run failed (" + run + ")"}));
        QCOMPARE(messages.types, QList<QtMsgType>({QtInfoMsg, QtInfoMsg, QtCriticalMsg, QtWarningMsg, QtCriticalMsg}));
        QCOMPARE(state.log.rowCount(), 5);
    }

    void hostReceivesOnlyWarningsAndErrorsByDefault()
    {
        const WorkspaceMessages messages{QString{}};
        WorkspaceState state{customSource([](const Invocation&) -> int { throw std::runtime_error("bad"); })};
        state.viewsReady(state.restore());
        QSignalSpy finished{&state, &WorkspaceState::finished};
        state.execution.start();
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(messages.types, QList<QtMsgType>({QtCriticalMsg, QtWarningMsg, QtCriticalMsg}));
        QVERIFY(messages.texts.first().startsWith("Step failed (graph start, run "));
        QVERIFY(messages.texts.first().endsWith(", node source)\nbad"));
        QCOMPARE(state.log.rowCount(), 5);
    }

    void issuesReachTheMessageHandlerOnce()
    {
        const WorkspaceMessages messages;
        WorkspaceState state{startup()};
        state.viewsReady({"Recovery \"warning\"", {}});
        state.refuse("Only 50% of %s\\n and %1 \"fits\"");
        state.refuse("Only 50% of %s\\n and %1 \"fits\"");
        state.refuse("First line\nSecond line");
        QCOMPARE(messages.texts.size(), 3);
        QCOMPARE(messages.texts.at(0), "Recovery \"warning\" (graph start)");
        QCOMPARE(messages.texts.at(1), "Only 50% of %s\\n and %1 \"fits\" (graph start)");
        QCOMPARE(messages.texts.at(2), "First line\nSecond line (graph start)");
        QCOMPARE(messages.types, QList<QtMsgType>(3, QtWarningMsg));
    }

    void longTextsReachTheMessageHandlerComplete_data()
    {
        QTest::addColumn<int>("length");
        QTest::newRow("longer than a summary") << 300;
        QTest::newRow("longer than the details") << 9000;
    }

    void longTextsReachTheMessageHandlerComplete()
    {
        QFETCH(int, length);
        // A log hides the secret after "Bearer". A shortened text can keep the end of it without that word.
        const QString text{"Refused\nBearer " + QString(length, 'x') + '.'};
        const auto fail{[text](const Invocation&) -> int { throw std::runtime_error(text.toStdString()); }};
        const WorkspaceMessages messages;
        WorkspaceState state{customSource(fail)};
        state.viewsReady({"Recovery: " + text, {}});
        state.refuse("Issue: " + text);
        QSignalSpy finished{&state, &WorkspaceState::finished};
        state.execution.start();
        QTRY_COMPARE(finished.size(), 1);
        const QString run{state.execution.report().value("id").toString()};
        QCOMPARE(messages.texts.at(0), "Recovery: " + text + " (graph start)");
        QCOMPARE(messages.texts.at(1), "Issue: " + text + " (graph start)");
        QCOMPARE(messages.texts.at(4), "Step failed (graph start, run " + run + ", node source)\n" + text);

        for (const int row : {0, 1, 4})
        {
            QCOMPARE(state.log.entry(row).message.size(), 256);
            QVERIFY(state.log.entry(row).details.size() <= 8192);
            QVERIFY(state.log.entry(row).message.endsWith("x."));
        }
    }

    void openingAnotherDocumentEndsTheRun_data()
    {
        QTest::addColumn<QString>("way");
        QTest::addColumn<bool>("deleted");
        for (const char* way : {"load", "add", "redo"})
        {
            QTest::addRow("%s", way) << way << false;
            QTest::addRow("%s and delete the workspace", way) << way << true;
        }
    }

    void openingAnotherDocumentEndsTheRun()
    {
        QFETCH(QString, way);
        QFETCH(bool, deleted);
        const auto wait{[](const Invocation& call)
                        {
                            while (!call.cancelled())
                                QThread::msleep(1);
                            return 7;
                        }};
        WorkspaceMessages messages;
        const QPointer<WorkspaceState> state{new WorkspaceState{customSource(wait)}};
        const auto cleanup{qScopeGuard([&state] { delete state.data(); })};
        state->viewsReady(state->restore());
        QVERIFY(state->editing.load(numbers("other")));
        state->editing.travel(WorkspaceHistory::Direction::Undo);
        state->execution.start();
        QTRY_COMPARE(messages.texts.size(), 2);
        const QString run{state->log.entry(0).runId};
        QVERIFY(!run.isEmpty());

        QString graph;
        int rows{-1};
        messages.received = [&]
        {
            graph = state->activeGraph().value("id").toString();
            rows = state->log.rowCount();
            if (deleted)
                delete state.data();
        };
        if (way == "load")
            QVERIFY(state->editing.load(numbers("other")));
        else if (way == "add")
            QVERIFY(state->editing.addGraph(numbers("other")));
        else
            state->editing.travel(WorkspaceHistory::Direction::Redo);
        QCOMPARE(messages.texts.mid(2),
                 QStringList{"Run ended because another graph was opened (graph start, run " + run + ")"});
        QCOMPARE(messages.types.last(), QtWarningMsg);
        QCOMPARE(graph, "other"); // the message waits for the new document
        QCOMPARE(rows, 0);
        QCOMPARE(state.isNull(), deleted);
    }

    void endOfTheRunComesBeforeTheNextDocumentsMessages_data()
    {
        QTest::addColumn<QString>("next");
        QTest::newRow("same graph ID") << QString{"start"};
        QTest::newRow("different graph ID") << QString{"other"};
    }

    void endOfTheRunComesBeforeTheNextDocumentsMessages()
    {
        QFETCH(QString, next);
        const WorkspaceMessages messages;
        WorkspaceState state{startup()};
        state.viewsReady(state.restore());
        connect(&state, &WorkspaceState::documentOpened, &state, [&state] { state.refuse("Refused by the host"); });
        state.execution.start();
        QVERIFY(state.editing.load(numbers(next), next + ".json"));
        QCOMPARE(messages.texts,
                 QStringList({"Run started (graph start)", "Run ended because another graph was opened (graph start)",
                              "Refused by the host (graph " + next + ")"}));
        QCOMPARE(column(state.log, 4), QStringList{"Refused by the host"});
        QCOMPARE(state.log.entry(0).graphId, next);
    }

    void messageHandlerCanDeleteTheWorkspace_data()
    {
        QTest::addColumn<QString>("message");
        for (const char* message : {"Recovery warning", "Invalid edit", "Run cancelled after a workspace change",
                                    "Run started", "Step running", "Step complete", "Run complete"})
            QTest::newRow(message) << message;
    }

    void messageHandlerCanDeleteTheWorkspace()
    {
        QFETCH(QString, message);
        WorkspaceMessages messages;
        const QPointer<WorkspaceState> state{new WorkspaceState{startup()}};
        messages.received = [&]
        {
            if (messages.texts.last().startsWith(message))
                delete state.data();
        };
        state->viewsReady({"Recovery warning", {}});
        if (state)
            state->refuse("Invalid edit");
        if (state)
            state->execution.start();
        if (state)
            state->execution.setInputContext({{"changed", true}});
        if (state)
            state->execution.start();
        QTRY_VERIFY(!state);
        QVERIFY(!messages.texts.filter(message).isEmpty());
    }

    void messageHandlerCanUseTheWorkspace()
    {
        WorkspaceMessages messages;
        WorkspaceState state{startup()};
        state.viewsReady(state.restore());
        messages.received = [&]
        {
            if (messages.texts.last().startsWith("Run started"))
                state.refuse("Refused by the handler");
            else if (messages.texts.last().startsWith("Run complete"))
                state.log.clear();
        };
        QSignalSpy finished{&state, &WorkspaceState::finished};
        state.execution.start();
        QCOMPARE(column(state.log, 4), QStringList({"Run started", "Refused by the handler"}));
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(state.log.rowCount(), 0);
        QCOMPARE(messages.texts.filter("Run started").size(), 1);
        QCOMPARE(messages.texts.filter("Step complete").size(), 2);
    }

    void nothingIsSavedBeforeTheViewsAreReady()
    {
        const QString file{path()};
        writeFile(file, readProject(numbers("recovered")));
        const QByteArray original{bytes(file)};
        WorkspaceState state{startup(file)};
        const WorkspaceState::RestoreIssues issues{state.restore()};
        QCOMPARE(state.activeGraph()["id"].toString(), QString("recovered"));
        QVERIFY(issues.recovery.isEmpty() && issues.library.isEmpty());

        state.editing.requestSelection("scale");
        state.storeRecovery();
        QCOMPARE(bytes(file), original);

        state.viewsReady(issues);
        QCOMPARE(bytes(file), original); // showing the document is not an edit
        state.editing.requestSelection("source");
        QVERIFY(bytes(file) != original);
        QCOMPARE(readFile(file)["workspace"].toObject()["active"].toString(), QString("recovered"));
    }

    void restoreIssuesAreReportedOnceTheViewsAreReady()
    {
        const QString file{path()};
        QFile damaged{file};
        QVERIFY(damaged.open(QIODevice::WriteOnly) && damaged.write("not json") > 0);
        damaged.close();
        WorkspaceState state{startup(file)};
        QStringList order;
        connect(&state, &WorkspaceState::workspaceUpdated, this, [&] { order << "shown"; });
        connect(&state, &WorkspaceState::issuesChanged, this,
                [&](const QStringList& issues) { order << "issue:" + issues.join('\n'); });
        connect(&state, &WorkspaceState::recoveryIssueChanged, this, [&] { order << "recovery"; });
        QSignalSpy diagnostics{&state, &WorkspaceState::diagnostic};
        const WorkspaceState::RestoreIssues issues{state.restore()};
        QVERIFY(issues.recovery.startsWith("Could not restore the last workspace."));
        QVERIFY(order.isEmpty() && diagnostics.isEmpty());
        state.viewsReady(issues);
        QCOMPARE(order, QStringList({"shown", "issue:", "recovery"}));
        QCOMPARE(diagnostics.size(), 1);
        QCOMPARE(diagnostics.first().first().toString(), issues.recovery);
    }

    void startupComponentConflictIsRetainedUntilAnEdit_data()
    {
        QTest::addColumn<bool>("fromRecovery");
        QTest::newRow("initial-document") << false;
        QTest::newRow("recovered-project") << true;
    }

    void startupComponentConflictIsRetainedUntilAnEdit()
    {
        QFETCH(bool, fromRecovery);
        const Object definition{scaleComponent()};
        Object alternate{definition};
        alternate["title"] = "Another scale";
        const Object project{{"projectVersion", 1},
                             {"id", "project"},
                             {"components", Array{definition}},
                             {"graphs", Array{componentGraph(alternate)}}};
        WorkspaceStartup options{startup()};
        if (fromRecovery)
        {
            options.autosaveFile = path();
            writeFile(options.autosaveFile, project);
        }
        else
            options.workflowData = project;
        WorkspaceState state{std::move(options)};
        QSignalSpy banners{&state, &WorkspaceState::issuesChanged};
        const WorkspaceState::RestoreIssues issues{state.restore()};
        QVERIFY(issues.recovery.isEmpty());
        QVERIFY(banners.isEmpty());
        state.viewsReady(issues);
        QVERIFY(!banners.isEmpty());
        const QStringList noticed{banners.last().first().toStringList()};
        QCOMPARE(noticed.size(), 1);
        QVERIFY(noticed.first().contains("twice is now twice-2"));
        QCOMPARE(findNode(state.activeGraph(), "tool").value("algorithm").toObject(), ref("twice-2"));
        state.editing.setView({20, 20}, 1.0);
        QCOMPARE(banners.last().first().toStringList(), noticed);
        state.notifyRunState();
        QCOMPARE(banners.last().first().toStringList(), noticed);
        state.editing.addNode(ref("number.source"), QPointF{400, 40});
        QVERIFY(banners.last().first().toStringList().isEmpty());
    }

    void presetWithAStandaloneComponentTableLoadsItsDefinition()
    {
        const Object definition{scaleComponent()};
        const Object graph{componentGraph(definition)};
        WorkspaceStartup options{startup()};
        options.presets.insert("Tool", graphForFile(graph));
        WorkspaceState state{std::move(options)};
        state.viewsReady(state.restore());
        state.editing.loadWorkflow(state.presets.value("Tool"));
        QCOMPARE(state.activeGraph(), graph);
        QCOMPARE(state.projectState.project().value("components").toArray(), Array{definition});
        QVERIFY(state.execution.validationIssues(state.activeGraph()).isEmpty());
        state.editing.travel(WorkspaceHistory::Direction::Undo);
        QCOMPARE(state.activeGraph(), numbers("start"));
        state.editing.travel(WorkspaceHistory::Direction::Redo);
        QCOMPARE(state.activeGraph(), graph);
    }

    void portableExportsKeepReferencedOpaqueDefinitions()
    {
        const Object definition{scaleComponent()};
        Object future{definition};
        future["componentVersion"] = 99;
        future["future"] = Object{{"form", "retained"}};
        Object graph{graphForFile(componentGraph(definition))};
        graph["components"] = Array{future};
        const QString recovery{path()};
        WorkspaceStartup options{startup(recovery)};
        options.workflowData = graph;
        WorkspaceState state{std::move(options)};
        state.viewsReady(state.restore());
        QVERIFY(state.execution.validationIssues(state.activeGraph()).join('\n').contains("missing component twice@1"));
        const QString graphPath{path()};
        state.files.save(graphPath, state.files.exportGraph());
        QCOMPARE(readFile(graphPath), graph);
        QCOMPARE(readFile(recovery + ".workflows.json").value("outer").toObject(), graph);

        const QString projectPath{path()};
        state.files.saveProject(projectPath);
        const Object saved{readFile(projectPath)};
        QCOMPARE(saved.value("components").toArray(), Array{future});
        QVERIFY(!saved.value("graphs").toArray().first().toObject().contains("components"));
        WorkspaceStartup reopenedOptions{startup()};
        reopenedOptions.workflowData = saved;
        WorkspaceState reopened{std::move(reopenedOptions)};
        const QString workspacePath{path()};
        reopened.files.save(workspacePath, reopened.files.exportWorkspace());
        QCOMPARE(readFile(workspacePath).value("graph").toObject(), graph);
    }

    void aReceiverCanDeleteTheStateAtStartup()
    {
        const auto survives{[this](auto signal)
                            {
                                WorkspaceStartup options{startup()};
                                options.liveUpdates = true;
                                QPointer<WorkspaceState> state{new WorkspaceState{options}};
                                connect(state, signal, this, [&state] { delete state; });
                                state->viewsReady({"recovery issue", "library issue"});
                                return !state.isNull();
                            }};
        QVERIFY(!survives(&WorkspaceState::workspaceUpdated));
        QVERIFY(!survives(&WorkspaceState::issuesChanged));
        QVERIFY(!survives(&WorkspaceState::recoveryIssueChanged));
    }

    void theRestoredUseModeIsNotAChange()
    {
        const QString file{path()};
        writeFile(file, withViewValue(readProject(numbers("tool")), "use", Object{{"mode", "use"}}));
        WorkspaceState state{startup(file)};
        QSignalSpy modes{&state, &WorkspaceState::useModeChanged};
        state.viewsReady(state.restore());
        QVERIFY(state.useMode());
        state.editing.requestSelection("scale");
        QCOMPARE(modes.size(), 0);
        state.editing.setUseMode(false);
        QCOMPARE(modes.size(), 1);
        QCOMPARE(modes.first().first().toBool(), false);
    }

    // The host hears about an invalid graph from the state, whether or not a view is attached. The views are
    // updated first, once per change.
    void validationIsReportedWithoutAView()
    {
        WorkspaceState state{startup()};
        state.viewsReady(state.restore());
        QStringList order;
        connect(&state, &WorkspaceState::workspaceUpdated, this, [&] { order << "shown"; });
        connect(&state, &WorkspaceState::runStateChanged, this, [&] { order << "run"; });
        connect(&state, &WorkspaceState::diagnostic, this, [&](const QString& message) { order << message; });
        state.editing.connectPorts({}, endpoint("scale", "number"), {});
        const QString issue{state.execution.validationIssues(state.activeGraph()).join('\n')};
        QVERIFY(!issue.isEmpty());
        QCOMPARE(order, QStringList({"shown", issue}));
        order.clear();
        state.execution.setInputContext(Object{{"changed", true}});
        QCOMPARE(order, QStringList({"run", issue}));
        order.clear();
        QVERIFY(state.editing.addGraph(numbers("other")));
        QCOMPARE(order, QStringList({"shown"})); // the new active graph is valid
        order.clear();
        QVERIFY(state.editing.activate("start"));
        QCOMPARE(order, QStringList({"shown", issue}));
        order.clear();
        QVERIFY(state.editing.removeGraph("other")); // the active graph and its issue stay as they are
        QCOMPARE(order, QStringList({"shown"}));
    }

    // source -> scale and source -> last, with keys this version does not know at every level.
    static Object annotated()
    {
        Object graph{numbers("annotated")};
        auto nodes = graph["nodes"].toArray();
        nodes.append(node("last", "number.scale", "multiply"));
        auto source{nodes[0].toObject()};
        source["note"] = "node";
        nodes[0] = source;
        graph["nodes"] = nodes;
        Object to{endpoint("scale", "number")};
        to["note"] = "end";
        graph["edges"] = Array{Object{{"from", endpoint("source", "number")}, {"to", to}, {"note", "first"}},
                               Object{{"from", endpoint("source", "number")}, {"to", endpoint("last", "number")}}};
        graph["note"] = "graph";
        return graph;
    }

    void nodeEditsKeepTheRestOfTheGraph()
    {
        const Object graph{annotated()};
        const Object changed{
            graph_edits::replaceNode(graph, node("scale", "number.scale", "multiply", {{"factor", 9}}))};
        QCOMPARE(findNode(changed, "scale")["params"].toObject()["factor"].toInt(), 9);
        QCOMPARE(findNode(changed, "source"), findNode(graph, "source"));
        QCOMPARE(changed["edges"], graph["edges"]);
        QCOMPARE(changed["note"].toString(), QString("graph"));
        QCOMPARE(graph_edits::replaceNode(graph, node("absent", "number.scale", "multiply")), graph);

        const Object removed{graph_edits::removeNode(graph, "scale")};
        QCOMPARE(removed["nodes"].toArray().size(), 2);
        QCOMPARE(removed["edges"].toArray(), Array{graph["edges"].toArray().at(1)});
        QCOMPARE(removed["note"].toString(), QString("graph"));
        QCOMPARE(graph_edits::removeNode(graph, "source")["edges"].toArray(), Array{});
    }

    void connectionsKeepTheirPlaceAndKeys()
    {
        const Registry registry{startup().registry};
        const Object graph{annotated()};
        const auto edges = graph["edges"].toArray();
        const Object source{endpoint("source", "number")};
        const Object scale{endpoint("scale", "number")};
        const Object last{endpoint("last", "number")};
        // Making a wire that exists already changes nothing.
        graph_edits::ConnectionEdit edit{graph_edits::connectPorts(graph, registry, source, scale, {})};
        QVERIFY(edit.issue.isEmpty());
        QCOMPARE(edit.graph, graph);
        // Another source replaces what feeds the input and keeps the saved input end.
        edit = graph_edits::connectPorts(graph, registry, last, scale, {});
        QVERIFY(edit.issue.isEmpty());
        const Object expected{{"from", last}, {"to", edges[0].toObject()["to"]}};
        QCOMPARE(edit.graph["edges"].toArray(), (Array{edges[1], expected}));
        // A wire dragged from one input to another leaves the first one free.
        edit = graph_edits::connectPorts(graph_edits::connectPorts(graph, registry, {}, last, {}).graph, registry,
                                         source, last, scale);
        QVERIFY(edit.issue.isEmpty());
        QCOMPARE(edit.graph["edges"].toArray(), (Array{Object{{"from", source}, {"to", last}}}));
        // An empty source disconnects.
        edit = graph_edits::connectPorts(graph, registry, {}, scale, {});
        QVERIFY(edit.issue.isEmpty());
        QCOMPARE(edit.graph["edges"].toArray(), Array{edges[1]});
        QCOMPARE(edit.graph["note"].toString(), QString("graph"));
    }

    void refusedConnectionsSayWhy()
    {
        const Registry registry{startup().registry};
        const Object graph{annotated()};
        const Object chained{
            graph_edits::connectPorts(graph, registry, endpoint("scale", "number"), endpoint("last", "number"), {})
                .graph};
        graph_edits::ConnectionEdit edit{
            graph_edits::connectPorts(chained, registry, endpoint("last", "number"), endpoint("scale", "number"), {})};
        QVERIFY2(edit.issue.contains("cycle"), qPrintable(edit.issue));
        QVERIFY(edit.graph.isEmpty());

        Array nodes{node("source", "number.source", "constant"), node("scale", "number.scale", "multiply")};
        Array edges;
        for (int i{0}; i < 256; ++i)
            edges.append(Object{{"from", endpoint("source", "number")}, {"to", endpoint("scale", QString::number(i))}});
        const Object full{{"schemaVersion", graphSchemaVersion}, {"id", "full"}, {"nodes", nodes}, {"edges", edges}};
        edit = graph_edits::connectPorts(full, registry, endpoint("source", "number"), endpoint("scale", "number"), {});
        QCOMPARE(edit.issue, QString("Connection limit reached."));
    }

    void viewWritersKeepOtherKeys()
    {
        const Object workspace{{"selection", "a"},
                               {"positions", Object{{"a", Object{{"x", 1}, {"y", 2}, {"note", "kept"}}}}},
                               {"viewport", Object{{"x", 0}, {"y", 0}, {"scale", 1}, {"note", "kept"}}}};
        QCOMPARE(workspace_view::selection(workspace), QString("a"));
        Object positions{workspace_view::positions(workspace)};
        positions["a"] = workspace_view::positionValue({30, 40}, positions.value("a").toObject());
        QCOMPARE(workspace_view::position(positions, "a"), QPointF(30, 40));
        QCOMPARE(positions["a"].toObject()["note"].toString(), QString("kept"));
        QCOMPARE(workspace_view::position(positions, "unsaved"), QPointF(16, 20));
        const Object moved{workspace_view::viewportValue({5, 6}, .5, workspace.value("viewport").toObject())};
        QCOMPARE(moved, (Object{{"x", 5}, {"y", 6}, {"scale", .5}, {"note", "kept"}}));
    }

    // An ID has at most 80 characters, and the number that tells two steps apart has to fit in them.
    void stepsWithTheLongestStepTypeIdCanBeAddedTwice()
    {
        WorkspaceStartup options{startup()};
        const QString stepType(80, 'x');
        options.registry.add(numberStep(stepType, "Long", {}, {"only", {}, {}, [](const Invocation&) { return 1; }}));
        WorkspaceState state{std::move(options)};
        QSignalSpy diagnostics{&state, &WorkspaceState::diagnostic};
        state.viewsReady(state.restore());
        for (int i{0}; i < 11; ++i)
            state.editing.addNode(ref(stepType), QPointF{300. * i, 0});
        QVERIFY2(diagnostics.isEmpty(), qPrintable(diagnostics.value(0).value(0).toString()));
        QStringList ids;
        for (const QJsonValue& value : state.activeGraph()["nodes"].toArray())
            ids << value.toObject()["id"].toString();
        QCOMPARE(ids.size(), 13);
        QCOMPARE(ids[2], stepType);
        QCOMPARE(ids[3], QString(78, 'x') + "-2");
        QCOMPARE(ids.last(), QString(77, 'x') + "-11");
    }

    // A card grows by one row per port. A new card leaves room for the one it goes below, whatever its height.
    void newCardsClearTallCards()
    {
        WorkspaceStartup options{startup()};
        QList<Port> inputs;
        for (int i{0}; i < 8; ++i)
            inputs.append({QString("in%1").arg(i), "number@1", true});
        options.registry.add(
            numberStep("number.merge", "Merge", inputs, {"sum", {}, {}, [](const Invocation&) { return 1; }}));
        WorkspaceState state{std::move(options)};
        state.viewsReady(state.restore());
        auto place{[&](const QString& id)
                   { return workspace_view::position(workspace_view::positions(state.projectState.workspace()), id); }};

        state.editing.addNode(ref("number.merge"), QPointF{1000, 0});
        const double height{48 + 21 * 8 + 10};
        state.editing.addNode(ref("number.source"));
        const QPointF below{place("number-source")};
        QCOMPARE(below.x(), 1000.);
        QVERIFY2(below.y() > height, qPrintable(QString::number(below.y())));

        // A tall card placed above another one clears it too.
        state.editing.addNode(ref("number.source"), QPointF{2000, 0});
        state.editing.addNode(ref("number.source"), QPointF{2000, 330});
        state.editing.requestSelection("number-source-2");
        state.editing.addNode(ref("number.merge"));
        const QPointF tall{place("number-merge-2")};
        QVERIFY2(tall.y() > 330, qPrintable(QString::number(tall.y())));

        // Cards of ordinary height keep the usual distance.
        state.editing.addNode(ref("number.source"), QPointF{3000, 0});
        state.editing.addNode(ref("number.scale"));
        QCOMPARE(place("number-scale"), QPointF(3000, 156));
    }
};

QTEST_GUILESS_MAIN(WorkspaceStateTests)
#include "workspaceState.moc"
