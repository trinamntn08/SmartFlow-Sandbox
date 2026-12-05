#include "demo.h"
#include "imageViewerWidget.h"
#include <smartflow/workflowData.h>
#include "workspaceWidget.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QMessageBox>
#include <QStandardPaths>

using namespace smartflow;

namespace
{
WorkspaceWidgetOptions configureDemo()
{
    WorkspaceWidgetOptions editorOptions;
    editorOptions.registry = demo::registry();
    demo::addImageSteps(editorOptions.registry);

    Object numberGraph{readFile(demo::prefix() + "/examples/number.graph.json")};
    editorOptions.initialWorkflowData = readFile(demo::prefix() + "/examples/number.workspace.json");
    editorOptions.presets.insert("Number scale", numberGraph);
    editorOptions.presets.insert("Image contours",
                                 readFile(demo::prefix() + "/examples/image-contours.graph.json"));
    return editorOptions;
}

void configureDefaultStorage(WorkspaceWidgetOptions& editorOptions)
{
    // Desktop automation can isolate recovery without using the user's normal app data folder.
    QString dataDirectory{qEnvironmentVariable("SMARTFLOW_TEST_DATA_DIR")};
    if (dataDirectory.isEmpty())
        dataDirectory = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    editorOptions.autosaveFile = dataDirectory + "/workspace.json";
}

demo::ImageViewerWidget* configureUi(WorkspaceWidgetOptions& editorOptions)
{
    demo::ImageViewerWidget* viewer{new demo::ImageViewerWidget(editorOptions.registry)};
    editorOptions.viewer = viewer;
    return viewer;
}

int launchApplication(QApplication& app, WorkspaceWidgetOptions editorOptions, demo::ImageViewerWidget* viewer,
                      const QCommandLineParser& commandLine)
{
    WorkspaceWidget editor(std::move(editorOptions));
    if (!commandLine.positionalArguments().isEmpty())
        editor.loadDocument(readFile(commandLine.positionalArguments().first()));
    if (commandLine.isSet("use"))
        editor.setUseMode(true);
    viewer->attach(editor);
    editor.setWindowTitle("SmartFlow Sandbox");
    editor.resize(1080, 720);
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
    commandLine.addHelpOption();
    commandLine.addOption({"use", "Open in Use mode: one component of the graph as a tool."});
    commandLine.addPositionalArgument("file", "Optional graph, workspace or project JSON file.", "[file]");
    commandLine.process(app);

    try
    {
        WorkspaceWidgetOptions editorOptions{configureDemo()};
        configureDefaultStorage(editorOptions);
        demo::ImageViewerWidget* viewer{configureUi(editorOptions)};
        return launchApplication(app, std::move(editorOptions), viewer, commandLine);
    }
    catch (const std::exception& error)
    {
        QMessageBox::critical(nullptr, "SmartFlow Sandbox", QString::fromUtf8(error.what()));
        return 1;
    }
}
