#include "desktopApplication.h"
#include "desktopOptions.h"
#include <QApplication>

int main(int argc, char** argv)
{
    QApplication app{argc, argv};
    demo::initializeDesktop();
    const demo::DesktopOptions startup{demo::parseDesktopOptions(app)};
    return demo::launchDemo(startup);
}
