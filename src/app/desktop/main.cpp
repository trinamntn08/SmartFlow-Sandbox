#include "demo.h"
#include "imageViewer.h"
#include <smartflow/document.h>
#include <smartflow/editor.h>
#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QMessageBox>
#include <QStandardPaths>
using namespace smartflow;

int main(int argc, char** argv)
{
    QApplication app{argc, argv};
    app.setApplicationName("SmartFlow Sandbox");
    app.setOrganizationName("SmartFlow");
    app.setWindowIcon(QIcon(":/icons/smartflow.png"));
    // Parse the profile, startup mode and optional document from the command line.
    QCommandLineParser commandLine;
    commandLine.addHelpOption();
    commandLine.addOption({"profile", "Directory for project recovery and named workflows.", "directory"});
    commandLine.addOption({"use", "Open in Use mode: one component of the graph as a tool."});
    commandLine.addPositionalArgument("document", "Optional graph, workspace or project JSON.", "[document]");
    commandLine.process(app);
    // Assemble the demo registry, restore or open a document, and launch the editor window.
    try
    {
        EditorOptions editorOptions;
        editorOptions.registry = demo::registry();
        demo::addImageSteps(editorOptions.registry);
        auto numberGraph{readFile(demo::prefix() + "/examples/number.graph.json")};
        editorOptions.initialDocument = readFile(demo::prefix() + "/examples/number.workspace.json");
        editorOptions.presets.insert("Number scale", numberGraph);
        editorOptions.presets.insert("Image contours",
                                     readFile(demo::prefix() + "/examples/image-contours.graph.json"));
        auto profileDirectory{commandLine.value("profile")};
        if (profileDirectory.isEmpty())
            profileDirectory = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        editorOptions.autosaveFile = profileDirectory + "/workspace.json";
        auto viewer{new demo::ImageViewer(editorOptions.registry)};
        editorOptions.viewer = viewer;
        Editor editor(std::move(editorOptions));
        if (!commandLine.positionalArguments().isEmpty())
            editor.loadDocument(readFile(commandLine.positionalArguments().first()));
        if (commandLine.isSet("use"))
            editor.setUseMode(true); // for the graph that the document or the recovery made active
        viewer->attach(editor);
        editor.setWindowTitle("SmartFlow Sandbox");
        editor.resize(1440, 940);
        editor.show();
        return app.exec();
    }
    catch (const std::exception& error)
    {
        QMessageBox::critical(nullptr, "SmartFlow Sandbox", QString::fromUtf8(error.what()));
        return 1;
    }
}
