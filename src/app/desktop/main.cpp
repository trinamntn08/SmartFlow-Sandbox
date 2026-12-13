#include "desktopApplication.h"
#include "desktopDemo.h"
#include "desktopOptions.h"
#include <QApplication>

int main(int argc, char** argv)
{
    namespace desktop = smartflow::desktop;
    QApplication app{argc, argv};
    desktop::initializeDesktop();
    const desktop::DesktopOptions startup{desktop::parseDesktopOptions(app)};
    return desktop::launchDesktop(startup, demo::createDesktopWorkspace);
}
