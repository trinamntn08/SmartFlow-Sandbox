#include "desktopOptions.h"
#include <QCommandLineParser>
#include <QStandardPaths>

namespace smartflow::desktop
{
void addDesktopOptions(QCommandLineParser& parser)
{
    parser.addHelpOption();
    parser.addOption({"use", "Open in Use mode: one component of the graph as a tool."});
    parser.addPositionalArgument("file", "Optional graph, workspace or project JSON file.", "[file]");
}

DesktopOptions desktopOptions(const QCommandLineParser& parser)
{
    DesktopOptions options;
    const QStringList files{parser.positionalArguments()};
    if (!files.isEmpty())
        options.file = files.first();
    options.useMode = parser.isSet("use");
    QString dataDirectory{qEnvironmentVariable("SMARTFLOW_TEST_DATA_DIR")};
    if (dataDirectory.isEmpty())
        dataDirectory = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    options.autosaveFile = dataDirectory + "/workspace.json";
    options.logDirectory = dataDirectory + "/logs";
    return options;
}

DesktopOptions parseDesktopOptions(const QCoreApplication& app)
{
    QCommandLineParser commandLine;
    addDesktopOptions(commandLine);
    commandLine.process(app);
    return desktopOptions(commandLine);
}
} // namespace smartflow::desktop
