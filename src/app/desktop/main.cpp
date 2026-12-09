#include "desktopApplication.h"
#include "desktopDemo.h"
#include "desktopOptions.h"
#include <QApplication>

int main(int argc, char** argv)
{
    QApplication app{argc, argv};
    smartflow::desktop::initializeDesktop();
    const smartflow::desktop::DesktopOptions startup{smartflow::desktop::parseDesktopOptions(app)};
    return smartflow::desktop::launchDesktop(startup, demo::createDesktopWorkspace);
}
