#include <smartflow/component.h>
#include <smartflow/project.h>
#include <smartflow/workflowWorkspaceWidget.h>
#include <QtTest>
#include <QtWidgets>
#include <algorithm>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <utility>

using namespace smartflow;
using WorkspaceWidget = WorkflowWorkspaceWidget;

static void check(bool passed, const char* message)
{
    if (!passed)
        throw std::runtime_error(message);
}

static Registry numberRegistry(Operation burst = {})
{
    auto stepType{[](QString id, QString title, Object inputs)
                  {
                      return Object{{"id", id},
                                    {"version", 1},
                                    {"title", title},
                                    {"inputs", inputs},
                                    {"output", Object{{"port", "number"}, {"schema", "number@1"}}}};
                  }};
    auto algorithm{[](QString id, QString parameter, double value)
                   {
                       return Object{{"id", id},
                                     {"version", 1},
                                     {"title", id},
                                     {"parameters", Object{{parameter, Object{{"default", value}}}}},
                                     {"execution", Object{{"reentrant", true}}}};
                   }};
    Registry registry;
    Step source{stepType("number.source", "Number source", {}),
                {{algorithm("constant", "value", 7), [](const Invocation& c) { return c.params.value("value"); }}}};
    if (burst)
        source.algorithms.append({algorithm("burst", "value", 7), std::move(burst)});
    registry.add(std::move(source));
    registry.add({stepType("number.scale", "Scale number", {{"number", "number@1"}}),
                  {{algorithm("multiply-native", "factor", 3), [](const Invocation& c)
                    { return c.inputs.value("number").toDouble() * c.params.value("factor").toDouble(); }}}});
    return registry;
}

static Object projectFor(const Object& project, int count)
{
    Object workspace{workspaceOf(project)};
    auto graph{workspace["graph"].toObject()};
    auto nodes{graph["nodes"].toArray()};
    check(nodes.size() == 2 && nodes[0].toObject()["id"] == "source" && nodes[1].toObject()["id"] == "scale",
          "expected the installed number.project.json example");
    if (count == 2)
    {
        auto scale{nodes[1].toObject()};
        scale["algorithm"] = Object{{"id", "multiply-native"}, {"version", 1}};
        nodes[1] = scale;
    }
    else
    {
        auto source{nodes[0].toObject()};
        nodes = {};
        Object positions;
        for (int i{0}; i < count; ++i)
        {
            QString id{QString("n%1").arg(i, 2, 10, QChar('0'))};
            source["id"] = id;
            nodes.append(source);
            positions[id] = Object{{"x", i % 8 * 240}, {"y", i / 8 * 150}};
        }
        workspace["positions"] = positions;
        workspace["selection"] = "n00";
        graph["edges"] = Array{};
    }
    graph["nodes"] = nodes;
    workspace["graph"] = graph;
    return withWorkspace(project, workspace);
}

static QWidget* expose(WorkspaceWidget& workspaceWidget)
{
    workspaceWidget.resize(1080, 720);
    workspaceWidget.show();
    check(QTest::qWaitForWindowExposed(&workspaceWidget), "workspaceWidget not exposed");
    QApplication::processEvents();
    QWidget* canvas{workspaceWidget.findChild<QWidget*>("canvas")};
    check(canvas && canvas->isVisible() && canvas->accessibleName() == "Graph canvas", "canvas not visible");
    QPushButton* run{workspaceWidget.findChild<QPushButton*>("run")};
    check(run && run->isEnabled(), "missing or disabled run button");
    return canvas;
}

/// @brief Collects timings from one run. Negative sample numbers are checked warm-ups.
struct Measurements
{
    QMap<QString, QList<double>> samples;
    qint64 largeBytes{0};

    void record(const QString& name, int sample, double elapsed)
    {
        if (sample >= 0)
            samples[name].append(elapsed);
    }

    Object summary() const
    {
        Object results{{"platform", QApplication::platformName()}, {"qt", qVersion()}, {"large_bytes", largeBytes}};
#ifdef _MSC_VER
        results["msvc"] = _MSC_VER;
#endif
        for (const QString& name : samples.keys())
        {
            QList<double> values{samples.value(name)};
            Array raw;
            for (double value : values)
                raw.append(value);
            std::sort(values.begin(), values.end());
            const double median{(values[values.size() / 2] + values[(values.size() - 1) / 2]) / 2};
            results[name] = Object{{"median_ms", median}, {"samples_ms", raw}};
        }
        return results;
    }
};

static void connectEditMeasurement(WorkspaceWidget& workspaceWidget, QObject& receiver, const QElapsedTimer& timer, int& changes,
                                   double& elapsed)
{
    QObject::connect(&workspaceWidget, &WorkspaceWidget::workspaceChanged, &receiver,
                     [&timer, &changes, &elapsed]
                     {
                         elapsed = timer.nsecsElapsed() / 1e6;
                         ++changes;
                     });
}

template <typename Action>
static void edit(Measurements& measurements, WorkspaceWidget& workspaceWidget, const QString& file, const QString& name, int sample,
                 Action action)
{
    QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QApplication::processEvents();
    const Object before{workspaceWidget.project()};
    QString revision;
    if (!file.isEmpty())
        revision = readFile(file)["autosaveRevision"].toString();
    QElapsedTimer timer;
    int changes{0};
    double elapsed{0};
    // The local receiver disconnects before the timer and counters go out of scope.
    QObject receiver;
    connectEditMeasurement(workspaceWidget, receiver, timer, changes, elapsed);
    timer.start();
    action();
    QApplication::processEvents();
    check(changes == 1 && workspaceWidget.project() != before, "expected exactly one accepted edit");
    if (!file.isEmpty())
    {
        Object saved{readFile(file)};
        QString current{saved.take("autosaveRevision").toString()};
        check(!current.isEmpty() && revision != current && saved == workspaceWidget.project(), "recovery mismatch");
    }
    measurements.record(name, sample, elapsed);
}

static void pan(Measurements& measurements, WorkspaceWidget& workspaceWidget, QWidget* canvas, const QString& file, const QString& name,
                int sample)
{
    canvas->setFocus();
    auto expected{workspaceWidget.workspace()["viewport"].toObject()};
    const bool left{sample % 2 == 0};
    expected["x"] = expected["x"].toDouble() + (left ? 45 : -45);
    edit(measurements, workspaceWidget, file, name, sample,
         [&] { QTest::keyClick(canvas, left ? Qt::Key_Left : Qt::Key_Right); });
    check(workspaceWidget.workspace()["viewport"].toObject() == expected, "pan failed");
}

static void smallEdits(Measurements& measurements, const WorkflowWorkspaceWidgetOptions& options)
{
    const QString file{options.autosaveFile};
    writeFile(file, options.initialWorkflowData);
    WorkspaceWidget workspaceWidget{options};
    QWidget* canvas{expose(workspaceWidget)};
    QWidget* divider{nullptr};
    for (QWidget* widget : workspaceWidget.findChildren<QWidget*>())
        if (widget->accessibleName() == "Resize columns")
            divider = widget;
    check(divider && divider->isVisible(), "missing divider");
    for (int i{-3}; i < 10; ++i)
    {
        const bool source{workspaceWidget.workspace()["selection"].toString() == "scale"};
        edit(measurements, workspaceWidget, file, "select", i,
             [&] {
                 QTest::mouseClick(canvas, Qt::LeftButton, {}, {source ? 30 : 200, 35});
             });
        check(workspaceWidget.workspace()["selection"].toString() == (source ? "source" : "scale"), "selection failed");
    }
    edit(measurements, workspaceWidget, file, "select", -1, [&] { QTest::mouseClick(canvas, Qt::LeftButton, {}, {200, 35}); });
    check(workspaceWidget.workspace()["selection"].toString() == "scale", "cannot select scale");
    for (int i{-3}; i < 10; ++i)
    {
        QScrollArea* inspector{workspaceWidget.findChild<QScrollArea*>()};
        check(inspector && inspector->widget(), "missing inspector");
        QPointer<QLineEdit> field{inspector->widget()->findChild<QLineEdit*>("param-factor")};
        check(field && field->isVisible(), "missing factor field");
        const int expected{i % 2 ? 4 : 3};
        field->setFocus();
        field->selectAll();
        QTest::keyClicks(field.data(), QString::number(expected));
        edit(measurements, workspaceWidget, file, "factor_enter", i,
             [&]
             {
                 check(!field.isNull(), "factor field disappeared before commit");
                 QTest::keyClick(field.data(), Qt::Key_Return);
             });
        auto scale{workspaceWidget.activeGraph()["nodes"].toArray()[1].toObject()};
        check(scale["params"].toObject()["factor"].toInt() == expected, "factor failed");
    }
    for (int i{-3}; i < 10; ++i)
    {
        pan(measurements, workspaceWidget, canvas, file, "pan", i);
        const double before{workspaceWidget.workspace()["viewport"].toObject()["scale"].toDouble()};
        const QPoint point{canvas->mapTo(&workspaceWidget, QPoint{100, 135})};
        edit(measurements, workspaceWidget, file, "zoom", i,
             [&] {
                 QTest::wheelEvent(workspaceWidget.windowHandle(), point, QPoint{0, i % 2 ? 120 : -120});
             });
        const double expected{before * (i % 2 ? 1.12 : 1 / 1.12)};
        check(qFuzzyCompare(workspaceWidget.workspace()["viewport"].toObject()["scale"].toDouble(), expected), "zoom failed");
        divider->setFocus();
        const int column{workspaceWidget.workspace()["column"].toInt()};
        edit(measurements, workspaceWidget, file, "divider", i,
             [&] { QTest::keyClick(divider, i % 2 ? Qt::Key_Right : Qt::Key_Left); });
        check(workspaceWidget.workspace()["column"].toInt() == column + (i % 2 ? 3 : -3), "divider failed");
    }
}

static void largeEdits(Measurements& measurements, WorkflowWorkspaceWidgetOptions options, const Object& large)
{
    const QString file{options.autosaveFile};
    const QString copy{file + ".copy"};
    writeFile(file, large);
    writeFile(copy, large);
    for (int i{-1}; i < 5; ++i)
    {
        QApplication::processEvents();
        Object expected{readFile(file)};
        expected.remove("autosaveRevision");
        QElapsedTimer timer;
        timer.start();
        WorkspaceWidget workspaceWidget{options};
        QWidget* canvas{expose(workspaceWidget)};
        measurements.record("restore_64", i, timer.nsecsElapsed() / 1e6);
        check(workspaceWidget.project() == expected && workspaceWidget.activeGraph()["nodes"].toArray().size() == 64,
              "restore failed");
        pan(measurements, workspaceWidget, canvas, file, "pan_save_64", i);
        const Object saved{readFile(file)};
        measurements.largeBytes = QFileInfo(file).size();
        timer.restart();
        writeFile(copy, saved);
        measurements.record("write_file_64", i, timer.nsecsElapsed() / 1e6);
        check(readFile(copy) == saved, "write mismatch");
    }
    options.autosaveFile.clear();
    options.initialWorkflowData = large;
    WorkspaceWidget memory{options};
    QWidget* canvas{expose(memory)};
    for (int i{-1}; i < 5; ++i)
        pan(measurements, memory, canvas, {}, "pan_memory_64", i);
}

static Object burstProject(const Object& project, const Registry& registry)
{
    const Object large{projectFor(project, 64)};
    Object workspace{workspaceOf(large)};
    auto graph{workspace.value("graph").toObject()};
    auto nodes{graph.value("nodes").toArray()};
    auto first{nodes.first().toObject()};
    first["algorithm"] = Object{{"id", "burst"}, {"version", 1}};
    nodes[0] = first;
    graph["nodes"] = nodes;
    QStringList chosen;
    for (const QJsonValue& node : nodes)
        chosen.append(node.toObject().value("id").toString());
    const Object choice{{"outputs", Array{Object{{"id", "number"}, {"node", "n00"}, {"port", "number"}}}}};
    const Object definition{makeComponent(graph, registry, chosen, "burst-group", "Burst group", choice)};
    workspace["graph"] = collapsed(graph, chosen, definition, "group");
    return withWorkspace(large, workspace);
}

/// @brief Counts run updates and times Gantt refreshes for one sample.
struct RunObservation
{
    QElapsedTimer rebuild;
    int progressCount{0};
    int rebuilt{0};
    QObject context;

    void connectSignals(WorkspaceWidget& workspaceWidget, QTreeWidget& gantt, Measurements& measurements, const QString& name, int sample)
    {
        QObject::connect(gantt.model(), &QAbstractItemModel::modelAboutToBeReset, &context, [this] { rebuild.start(); });
        QObject::connect(&workspaceWidget, &WorkspaceWidget::progress, &context,
                         [this, &measurements, &name, sample](const Object&)
                         {
                             ++progressCount;
                             if (rebuild.isValid())
                             {
                                 ++rebuilt;
                                 measurements.record(name + "_gantt_to_progress", sample, rebuild.nsecsElapsed() / 1e6);
                                 rebuild.invalidate();
                             }
                         });
    }
};

static void measureRun(Measurements& measurements, WorkspaceWidget& workspaceWidget, QTreeWidget& gantt, const QString& name, int sample)
{
    QElapsedTimer run;
    RunObservation observation;
    observation.connectSignals(workspaceWidget, gantt, measurements, name, sample);
    QSignalSpy finished{&workspaceWidget, &WorkspaceWidget::finished};
    run.start();
    workspaceWidget.start();
    check(finished.count() == 1 || finished.wait(20000), "burst did not finish");
    measurements.record(name + "_run", sample, run.nsecsElapsed() / 1e6);
    check(finished.count() == 1 && observation.progressCount > 0 && observation.rebuilt > 0,
          "missing run delivery or Gantt refresh");
    const Object report{workspaceWidget.lastRun()};
    const auto values{report.value("values").toObject()};
    check(report.value("phase") == "complete" && values.value("group").toObject().value("number") == 7 &&
              gantt.topLevelItemCount() == 64,
          "burst changed the settled result or Gantt rows");
}

static void measureCancellation(Measurements& measurements, WorkspaceWidget& workspaceWidget, QWidget& canvas, int sample)
{
    auto run{workspaceWidget.findChild<QPushButton*>("run")};
    Object workspace{workspaceWidget.workspace()};
    workspace["selection"] = QJsonValue::Null;
    check(workspaceWidget.loadDocument(workspace), "could not clear the selection for the held run");
    QSignalSpy progress{&workspaceWidget, &WorkspaceWidget::progress};
    QSignalSpy finished{&workspaceWidget, &WorkspaceWidget::finished};
    workspaceWidget.setInputContext({{"hold", true}});
    QTest::mouseClick(run, Qt::LeftButton);
    QElapsedTimer deadline;
    deadline.start();
    const auto held = [&]
    {
        const auto nodes{workspaceWidget.lastRun().value("nodes").toObject()};
        return nodes.value("group.n00").toObject().value("fraction").toDouble() >= .25;
    };
    while (!held() && deadline.elapsed() < 5000)
        progress.wait(200);
    check(held() && run->text() == "Cancel pipeline", "producer did not reach the held step");
    const auto before{workspaceWidget.workspace().value("viewport").toObject()};
    canvas.setFocus();
    QTest::keyClick(&canvas, Qt::Key_Tab);
    QTest::keyClick(&canvas, Qt::Key_Space);
    check(workspaceWidget.workspace().value("selection") == "group", "keyboard selection did not reach the held run's canvas");
    QTest::keyClick(&canvas, Qt::Key_Left);
    check(workspaceWidget.workspace().value("viewport") != before, "keyboard pan did not reach the canvas during execution");
    QElapsedTimer cancel;
    cancel.start();
    QTest::mouseClick(run, Qt::LeftButton);
    check(finished.count() == 1 || finished.wait(5000), "held run did not cancel");
    measurements.record("cancel_to_idle", sample, cancel.nsecsElapsed() / 1e6);
    check(finished.count() == 1 && workspaceWidget.lastRun().value("phase") == "cancelled" && run->text() == "Run pipeline",
          "cancellation did not settle once and restore the Run button");
}

static void burstRuns(Measurements& measurements, WorkflowWorkspaceWidgetOptions options, const Object& project)
{
    options.registry = numberRegistry(
        [](const Invocation& call) -> QJsonValue
        {
            if (call.context.value("hold").toBool())
            {
                call.progress(.25);
                while (!call.cancelled())
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                return {};
            }
            for (int i{1}; i <= 64 && !call.cancelled(); ++i)
            {
                call.publish(i);
                call.progress(i / 100.);
            }
            return call.params.value("value");
        });
    options.initialWorkflowData = burstProject(project, options.registry);
    options.autosaveFile.clear();
    WorkspaceWidget workspaceWidget{options};
    QWidget* canvas{expose(workspaceWidget)};
    auto gantt{workspaceWidget.findChild<QTreeWidget*>("ganttRows")};
    check(gantt, "missing Gantt widget");
    for (const ExecutionOptions::Mode mode : {ExecutionOptions::Sequential, ExecutionOptions::Parallel})
    {
        workspaceWidget.setExecutionOptions({mode, 4});
        const QString name{mode == ExecutionOptions::Parallel ? "parallel" : "sequential"};
        for (int sample{-1}; sample < 5; ++sample)
        {
            workspaceWidget.setInputContext({{"scenario", name}, {"sample", sample}});
            measureRun(measurements, workspaceWidget, *gantt, name + "_cold", sample);
            measureRun(measurements, workspaceWidget, *gantt, name + "_warm", sample);
        }
    }
    for (int sample{-1}; sample < 5; ++sample)
        measureCancellation(measurements, workspaceWidget, *canvas, sample);
}

int main(int argc, char** argv)
{
    if (argc < 3 || argc > 4)
    {
        std::cerr << "Usage: qtmeasure <number.project.json> <existing profile parent directory> [--burst]\n";
        return 2;
    }
    try
    {
        QTemporaryDir directory{QString::fromLocal8Bit(argv[2]) + "/profile-XXXXXX"};
        check(directory.isValid(), "cannot create profile");
        check(qputenv("SMARTFLOW_TEST_DATA_DIR", directory.path().toUtf8()), "cannot set test profile");
        QApplication app{argc, argv};
        check(app.platformName() == "windows", "native windows required");
        const bool burst{app.arguments().size() == 4 && app.arguments().last() == "--burst"};
        check(burst || app.arguments().size() == 3, "expected project file and profile parent directory");
        app.setQuitOnLastWindowClosed(false);
        const Object project{readProject(readFile(app.arguments()[1]))};
        WorkflowWorkspaceWidgetOptions options;
        options.registry = numberRegistry();
        options.initialWorkflowData = projectFor(project, 2);
        options.autosaveFile = directory.filePath("workspace.json");
        Measurements measurements;
        if (burst)
            burstRuns(measurements, options, project);
        else
        {
            smallEdits(measurements, options);
            largeEdits(measurements, options, projectFor(project, 64));
        }
        std::cout << QJsonDocument(measurements.summary()).toJson().constData();
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
