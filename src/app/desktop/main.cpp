#include "desktopApplication.h"
#include "desktopDemo.h"
#include "desktopLogging.h"
#include "desktopOptions.h"
#include <QApplication>

int main(int argc, char** argv)
{
    namespace desktop = smartflow::desktop;
    QApplication app{argc, argv};
    desktop::initializeDesktop();
    // --help and a wrong option end the app here, before it creates a log.
    const desktop::DesktopOptions startup{desktop::parseDesktopOptions(app)};
    const desktop::DesktopLogging logging{startup.logDirectory};
    return desktop::launchDesktop(startup, demo::createDesktopWorkspace);
}
