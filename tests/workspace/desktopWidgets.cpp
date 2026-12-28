#include "support.h"
#include "../../src/workspace/ui/workspaceViewerPanel.h"
#include "desktopOptions.h"
#include "imageDemo.h"
#include "imagePreviewWidget.h"
#include "imageViewerWidget.h"
#include <smartflow/graphData.h>
#include <QtWidgets>
#include <memory>

using namespace smartflow;

/// @brief The default Viewer, and the image Viewer and command line of the desktop application.
class DesktopWidgetTests final : public WorkspaceTest
{
    Q_OBJECT

  private slots:

    void viewerSaysWhyAPortHasNoValue()
    {
        const WorkflowWorkspaceWidgetOptions options{opts()};
        const Object graph{sourceGraph("graph", 7)};
        WorkspaceViewerPanel viewer{options.registry};
        const std::unique_ptr<QWidget> panel{&viewer.viewerOrDefault(nullptr)};
        const auto text{[&](const Object& run)
                        {
                            viewer.refresh(graph, "source", run);
                            return panel->findChild<QLabel*>("resultValue")->text();
                        }};
        QCOMPARE(text({}), "Run the pipeline to view its output");
        QCOMPARE(text({{"graph", graph}, {"phase", "running"}}), "Waiting for value…");
        // The report can gain texts, and an empty run has none.
        for (const char* phase : {"complete", "failed", "cancelled", "unknown", ""})
            QCOMPARE(text({{"graph", graph}, {"phase", phase}}), "No value available for this port.");
        const Object nodes{{"source", Object{{"reason", "Stopped."}}}};
        QCOMPARE(text({{"graph", graph}, {"phase", "running"}, {"nodes", nodes}}), "Stopped.");
    }

    // The desktop Viewer shows a pending status, the decoded output, or the reason decoding failed.
    void imageViewerShowsRunImage()
    {
        WorkflowWorkspaceWidgetOptions o{opts()};
        QImage pixels{6, 4, QImage::Format_RGB32};
        pixels.fill(QColor(255, 128, 0));
        const Object png{demo::imageValue(pixels)};
        QImage alternatePixels{3, 2, QImage::Format_RGB32};
        alternatePixels.fill(Qt::blue);
        const Object alternate{demo::imageValue(alternatePixels)};
        Object broken{png};
        broken["data"] = "AAAA";
        auto fill{[png, alternate, broken](const Invocation& call) -> QJsonValue {
            return Object{{"reference", alternate}, {"image", call.params.value("broken").toBool() ? broken : png}};
        }};
        Step step;
        step.id = "test.image";
        step.title = "Test image";
        step.outputs = {{"reference", "image@1"}, {"image", "image@1"}};
        step.methods = {{"fill", "Fill", {{"broken", {}, Toggle{}}}, fill}};
        o.registry.add(step);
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
        QTRY_COMPARE(preview->imageSize(), QSize(3, 2)); // Declaration order puts reference before image.
        chooseViewerPort(e, {45, 35}, "Outputs", "image");
        QTRY_COMPARE(preview->imageSize(), QSize(6, 4));
        QVERIFY(preview->text().isEmpty());
        QLabel* details{viewer->findChild<QLabel*>("imageDetails")};
        QCOMPARE(details->text(), QString("6 %1 4 pixels").arg(QChar(0x00D7)));
        QCOMPARE(preview->accessibleDescription(), details->text());
        QVERIFY(painted(preview, preview->rect().center(),
                        [](QColor color) { return color.red() > 240 && qAbs(color.green() - 128) < 8; }));

        chooseViewerPort(e, {45, 35}, "Outputs", "reference");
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
        QTRY_COMPARE(preview->imageSize(), QSize(6, 4));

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
        chooseViewerPort(e, {45, 35}, "Outputs", "reference");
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

static const TestArea<DesktopWidgetTests> area{"desktopWidgets"};
#include "desktopWidgets.moc"
