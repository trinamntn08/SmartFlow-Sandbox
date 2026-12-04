#include "demo.h"
#include "imageViewer.h"
#include <smartflow/editor.h>
#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QMessageBox>
#include <QStandardPaths>
using namespace smartflow;

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("SmartFlow Sandbox");
    app.setOrganizationName("SmartFlow");
    app.setWindowIcon(QIcon(":/icons/smartflow.png"));
    QCommandLineParser args;
    args.addHelpOption();
    args.addOption({"profile", "Directory for project recovery and named workflows.", "directory"});
    args.addOption({"use", "Open in Use mode: one component of the graph as a tool."});
    args.addPositionalArgument("document", "Optional graph, workspace or project JSON.", "[document]");
    args.process(app);
    try
    {
        EditorOptions o;
        o.registry = demo::registry();
        demo::addImageSteps(o.registry);
        auto graph = readFile(demo::prefix() + "/examples/number.graph.json");
        o.initialDocument = readFile(demo::prefix() + "/examples/number.workspace.json");
        o.presets.insert("Number scale", graph);
        o.presets.insert("Image contours", readFile(demo::prefix() + "/examples/image-contours.graph.json"));
        auto dir = args.value("profile");
        if (dir.isEmpty())
            dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        o.autosaveFile = dir + "/workspace.json";
        auto viewer = new demo::ImageViewer(o.registry);
        o.viewer = viewer;
        Editor editor(std::move(o));
        if (!args.positionalArguments().isEmpty())
            editor.loadDocument(readFile(args.positionalArguments().first()));
        if (args.isSet("use"))
            editor.setUseMode(true); // for the graph that the document or the recovery made active
        viewer->attach(editor);
        editor.setWindowTitle("SmartFlow Sandbox");
        editor.resize(1440, 940);
        editor.show();
        return app.exec();
    }
    catch (const std::exception& e)
    {
        QMessageBox::critical(nullptr, "SmartFlow Sandbox", QString::fromUtf8(e.what()));
        return 1;
    }
}
