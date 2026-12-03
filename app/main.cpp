#include "demo.h"
#include <smartflow/Editor.h>
#include <QApplication>
#include <QCommandLineParser>
#include <QMessageBox>
#include <QStandardPaths>
using namespace smartflow;
int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setApplicationName("SmartFlow Sandbox");
    app.setOrganizationName("SmartFlow");
    QCommandLineParser args;
    args.addHelpOption();
    args.addOption({"profile", "Directory for workspace recovery and named workflows.", "directory"});
    args.addPositionalArgument("document", "Optional graph or workspace JSON.", "[document]");
    args.process(app);
    try {
        EditorOptions o;
        o.registry = demo::registry();
        auto graph = readFile(demo::prefix() + "/examples/number.graph.json");
        o.initialDocument = readFile(demo::prefix() + "/examples/number.workspace.json");
        o.presets.insert("Number scale", graph);
        auto dir = args.value("profile");
        if (dir.isEmpty())
            dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        o.autosaveFile = dir + "/workspace.json";
        Editor editor(std::move(o));
        if (!args.positionalArguments().isEmpty())
            editor.loadDocument(readFile(args.positionalArguments().first()));
        editor.setWindowTitle("SmartFlow Sandbox");
        editor.resize(1440, 940);
        editor.show();
        return app.exec();
    } catch (const std::exception& e) {
        QMessageBox::critical(nullptr, "SmartFlow Sandbox", QString::fromUtf8(e.what()));
        return 1;
    }
}
