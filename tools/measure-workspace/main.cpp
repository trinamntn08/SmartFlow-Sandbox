#include <smartflow/project.h>
#include <smartflow/workflowWorkspaceWidget.h>
#include <QtTest>
#include <QtWidgets>
#include <algorithm>
#include <iostream>
#include <stdexcept>

using namespace smartflow;
using Editor = WorkflowWorkspaceWidget;

static void check(bool passed, const char* message)
{
    if (!passed)
        throw std::runtime_error(message);
}

static Registry numberRegistry()
{
    auto contract{[](QString id, QString title, Object inputs)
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
    registry.add({contract("number.source", "Number source", {}),
                  {{algorithm("constant", "value", 7), [](const Invocation& c) { return c.params.value("value"); }}}});
    registry.add({contract("number.scale", "Scale number", {{"number", "number@1"}}),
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

static QWidget* expose(Editor& editor)
{
    editor.resize(1080, 720);
    editor.show();
    check(QTest::qWaitForWindowExposed(&editor), "editor not exposed");
    QApplication::processEvents();
    QWidget* canvas{editor.findChild<QWidget*>("canvas")};
    check(canvas && canvas->isVisible() && canvas->accessibleName() == "Graph canvas", "canvas not visible");
    QPushButton* run{editor.findChild<QPushButton*>("run")};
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

template <typename Action>
static void edit(Measurements& measurements, Editor& editor, const QString& file, const QString& name, int sample,
                 Action action)
{
    QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QApplication::processEvents();
    const Object before{editor.project()};
    QString revision;
    if (!file.isEmpty())
        revision = readFile(file)["autosaveRevision"].toString();
    QElapsedTimer timer;
    int changes{0};
    double elapsed{0};
    // The local receiver disconnects before the timer and counters go out of scope.
    QObject receiver;
    QObject::connect(&editor, &Editor::workspaceChanged, &receiver,
                     [&]
                     {
                         elapsed = timer.nsecsElapsed() / 1e6;
                         ++changes;
                     });
    timer.start();
    action();
    QApplication::processEvents();
    check(changes == 1 && editor.project() != before, "expected exactly one accepted edit");
    if (!file.isEmpty())
    {
        Object saved{readFile(file)};
        QString current{saved.take("autosaveRevision").toString()};
        check(!current.isEmpty() && revision != current && saved == editor.project(), "recovery mismatch");
    }
    measurements.record(name, sample, elapsed);
}

static void pan(Measurements& measurements, Editor& editor, QWidget* canvas, const QString& file, const QString& name,
                int sample)
{
    canvas->setFocus();
    auto expected{editor.workspace()["viewport"].toObject()};
    const bool left{sample % 2 == 0};
    expected["x"] = expected["x"].toDouble() + (left ? 45 : -45);
    edit(measurements, editor, file, name, sample,
         [&] { QTest::keyClick(canvas, left ? Qt::Key_Left : Qt::Key_Right); });
    check(editor.workspace()["viewport"].toObject() == expected, "pan failed");
}

static void smallEdits(Measurements& measurements, const WorkflowWorkspaceWidgetOptions& options)
{
    const QString file{options.autosaveFile};
    writeFile(file, options.initialWorkflowData);
    Editor editor{options};
    QWidget* canvas{expose(editor)};
    QWidget* divider{nullptr};
    for (QWidget* widget : editor.findChildren<QWidget*>())
        if (widget->accessibleName() == "Resize columns")
            divider = widget;
    check(divider && divider->isVisible(), "missing divider");
    for (int i{-3}; i < 10; ++i)
    {
        const bool source{editor.workspace()["selection"].toString() == "scale"};
        edit(measurements, editor, file, "select", i,
             [&] {
                 QTest::mouseClick(canvas, Qt::LeftButton, {}, {source ? 30 : 200, 35});
             });
        check(editor.workspace()["selection"].toString() == (source ? "source" : "scale"), "selection failed");
    }
    edit(measurements, editor, file, "select", -1, [&] { QTest::mouseClick(canvas, Qt::LeftButton, {}, {200, 35}); });
    check(editor.workspace()["selection"].toString() == "scale", "cannot select scale");
    for (int i{-3}; i < 10; ++i)
    {
        QScrollArea* inspector{editor.findChild<QScrollArea*>()};
        check(inspector && inspector->widget(), "missing inspector");
        QPointer<QLineEdit> field{inspector->widget()->findChild<QLineEdit*>("param-factor")};
        check(field && field->isVisible(), "missing factor field");
        const int expected{i % 2 ? 4 : 3};
        field->setFocus();
        field->selectAll();
        QTest::keyClicks(field.data(), QString::number(expected));
        edit(measurements, editor, file, "factor_enter", i,
             [&]
             {
                 check(!field.isNull(), "factor field disappeared before commit");
                 QTest::keyClick(field.data(), Qt::Key_Return);
             });
        auto scale{editor.graph()["nodes"].toArray()[1].toObject()};
        check(scale["params"].toObject()["factor"].toInt() == expected, "factor failed");
    }
    for (int i{-3}; i < 10; ++i)
    {
        pan(measurements, editor, canvas, file, "pan", i);
        const double before{editor.workspace()["viewport"].toObject()["scale"].toDouble()};
        const QPoint point{canvas->mapTo(&editor, QPoint{100, 135})};
        edit(measurements, editor, file, "zoom", i,
             [&] {
                 QTest::wheelEvent(editor.windowHandle(), point, QPoint{0, i % 2 ? 120 : -120});
             });
        const double expected{before * (i % 2 ? 1.12 : 1 / 1.12)};
        check(qFuzzyCompare(editor.workspace()["viewport"].toObject()["scale"].toDouble(), expected), "zoom failed");
        divider->setFocus();
        const int column{editor.workspace()["column"].toInt()};
        edit(measurements, editor, file, "divider", i,
             [&] { QTest::keyClick(divider, i % 2 ? Qt::Key_Right : Qt::Key_Left); });
        check(editor.workspace()["column"].toInt() == column + (i % 2 ? 3 : -3), "divider failed");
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
        Editor editor{options};
        QWidget* canvas{expose(editor)};
        measurements.record("restore_64", i, timer.nsecsElapsed() / 1e6);
        check(editor.project() == expected && editor.graph()["nodes"].toArray().size() == 64, "restore failed");
        pan(measurements, editor, canvas, file, "pan_save_64", i);
        const Object saved{readFile(file)};
        measurements.largeBytes = QFileInfo(file).size();
        timer.restart();
        writeFile(copy, saved);
        measurements.record("write_file_64", i, timer.nsecsElapsed() / 1e6);
        check(readFile(copy) == saved, "write mismatch");
    }
    options.autosaveFile.clear();
    options.initialWorkflowData = large;
    Editor memory{options};
    QWidget* canvas{expose(memory)};
    for (int i{-1}; i < 5; ++i)
        pan(measurements, memory, canvas, {}, "pan_memory_64", i);
}

int main(int argc, char** argv)
{
    if (argc != 3)
    {
        std::cerr << "Usage: qtmeasure <number.project.json> <existing profile parent directory>\n";
        return 2;
    }
    try
    {
        QTemporaryDir directory{QString::fromLocal8Bit(argv[2]) + "/profile-XXXXXX"};
        check(directory.isValid(), "cannot create profile");
        check(qputenv("SMARTFLOW_TEST_DATA_DIR", directory.path().toUtf8()), "cannot set test profile");
        QApplication app{argc, argv};
        check(app.platformName() == "windows", "native windows required");
        check(app.arguments().size() == 3, "expected project file and profile parent directory");
        app.setQuitOnLastWindowClosed(false);
        const Object project{readProject(readFile(app.arguments()[1]))};
        WorkflowWorkspaceWidgetOptions options;
        options.registry = numberRegistry();
        options.initialWorkflowData = projectFor(project, 2);
        options.autosaveFile = directory.filePath("workspace.json");
        Measurements measurements;
        smallEdits(measurements, options);
        largeEdits(measurements, options, projectFor(project, 64));
        std::cout << QJsonDocument(measurements.summary()).toJson().constData();
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
