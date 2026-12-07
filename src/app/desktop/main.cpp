#include "demo.h"
#include "desktopOptions.h"
#include "imageViewerWidget.h"
#include <smartflow/workspaceData.h>
#include <smartflow/workflowWorkspaceWidget.h>
#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QMessageBox>

using namespace smartflow;

namespace
{
WorkflowWorkspaceWidgetOptions configureDemo()
{
    WorkflowWorkspaceWidgetOptions editorOptions;
    editorOptions.registry = demo::registry();
    demo::addImageSteps(editorOptions.registry);

    Object numberGraph{readFile(demo::prefix() + "/examples/number.graph.json")};
    editorOptions.initialWorkflowData = readFile(demo::prefix() + "/examples/number.workspace.json");
    editorOptions.presets.insert("Number scale", numberGraph);
    editorOptions.presets.insert("Image contours", readFile(demo::prefix() + "/examples/image-contours.graph.json"));
    return editorOptions;
}

demo::ImageViewerWidget* configureUi(WorkflowWorkspaceWidgetOptions& editorOptions)
{
    demo::ImageViewerWidget* viewer{new demo::ImageViewerWidget(editorOptions.registry)};
    editorOptions.viewer = viewer;
    return viewer;
}

int launchApplication(QApplication& app, WorkflowWorkspaceWidgetOptions editorOptions, demo::ImageViewerWidget* viewer,
                      const demo::DesktopOptions& startup)
{
    WorkflowWorkspaceWidget editor(std::move(editorOptions));
    if (!startup.file.isEmpty())
        editor.loadDocument(readFile(startup.file));
    if (startup.useMode)
        editor.setUseMode(true);
    viewer->attach(editor);
    editor.setWindowTitle("SmartFlow Sandbox");
    editor.resize(startup.windowSize);
    editor.show();
    return app.exec();
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app{argc, argv};
    app.setApplicationName("SmartFlow Sandbox");
    app.setOrganizationName("SmartFlow");
    app.setWindowIcon(QIcon(":/icons/smartflow.png"));

    // Parse command-line arguments for the startup mode (--use) and optional file.
    QCommandLineParser commandLine;
    demo::addDesktopOptions(commandLine);
    commandLine.process(app);

    try
    {
        const demo::DesktopOptions startup{demo::desktopOptions(commandLine)};
        WorkflowWorkspaceWidgetOptions editorOptions{configureDemo()};
        editorOptions.autosaveFile = startup.autosaveFile;
        demo::ImageViewerWidget* viewer{configureUi(editorOptions)};
        return launchApplication(app, std::move(editorOptions), viewer, startup);
    }
    catch (const std::exception& error)
    {
        QMessageBox::critical(nullptr, "SmartFlow Sandbox", QString::fromUtf8(error.what()));
        return 1;
    }
}
