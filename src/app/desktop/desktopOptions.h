#pragma once
#include <QSize>
#include <QString>

QT_BEGIN_NAMESPACE
class QCommandLineParser;
class QCoreApplication;
QT_END_NAMESPACE

namespace smartflow::desktop
{
/// @brief Holds what the standalone app opens at startup and where it keeps its recovery data and its log.
struct DesktopOptions
{
    QString file;        // a graph, workspace or project to open, or empty
    bool useMode{false}; // open in Use mode: one component of the graph as a tool
    // Recovery data and the log go to SMARTFLOW_TEST_DATA_DIR when it is set, so desktop automation stays out of
    // the user's app data folder.
    QString autosaveFile;
    QString logDirectory;
    QSize windowSize{1080, 720};
};

// Adds the --use option and the optional file argument.
void addDesktopOptions(QCommandLineParser& parser);
// The options of a parsed command line. The data folder is read when this is called.
DesktopOptions desktopOptions(const QCommandLineParser& parser);
DesktopOptions parseDesktopOptions(const QCoreApplication& app);
} // namespace smartflow::desktop
