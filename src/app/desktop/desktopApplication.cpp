#include "desktopApplication.h"
#include "desktopOptions.h"
#include <smartflow/workflowWorkspaceWidget.h>
#include <smartflow/workspaceData.h>
#include <QApplication>
#include <QIcon>
#include <QLoggingCategory>
#include <QMessageBox>
#include <exception>

namespace smartflow::desktop
{
namespace
{
Q_LOGGING_CATEGORY(desktopLog, "smartflow.desktop")
} // namespace

void initializeDesktop()
{
    QApplication::setApplicationName("SmartFlow Sandbox");
    QApplication::setOrganizationName("SmartFlow");
    QApplication::setWindowIcon(QIcon(":/icons/smartflow.png"));
}

int launchDesktop(const DesktopOptions& startup, DesktopWorkspace (*createWorkspace)(const QString& autosaveFile))
{
    try
    {
        DesktopWorkspace workspace{createWorkspace(startup.autosaveFile)};
        WorkflowWorkspaceWidget& workspaceWidget{*workspace.workspaceWidget};
        if (!startup.file.isEmpty())
            workspaceWidget.loadDocument(readFile(startup.file));
        if (startup.useMode)
            workspaceWidget.setUseMode(true);
        if (workspace.attachViewer)
            workspace.attachViewer(workspaceWidget);
        workspaceWidget.setWindowTitle(QApplication::applicationName());
        workspaceWidget.resize(startup.windowSize);
        workspaceWidget.show();
        return QApplication::exec();
    }
    catch (const std::exception& error)
    {
        const QString text{QString::fromUtf8(error.what())};
        qCCritical(desktopLog).noquote() << text;
        QMessageBox message{QMessageBox::Critical, QApplication::applicationName(), {}, QMessageBox::Ok};
        message.setTextFormat(Qt::PlainText);
        message.setText(text);
        message.exec();
        return 1;
    }
}
} // namespace smartflow::desktop
