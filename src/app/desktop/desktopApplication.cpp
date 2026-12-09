#include "desktopApplication.h"
#include "desktopOptions.h"
#include <smartflow/workflowWorkspaceWidget.h>
#include <smartflow/workspaceData.h>
#include <QApplication>
#include <QIcon>
#include <QMessageBox>
#include <exception>

namespace smartflow::desktop
{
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
        WorkflowWorkspaceWidget& editor{*workspace.editor};
        if (!startup.file.isEmpty())
            editor.loadDocument(readFile(startup.file));
        if (startup.useMode)
            editor.setUseMode(true);
        if (workspace.attachViewer)
            workspace.attachViewer(editor);
        editor.setWindowTitle(QApplication::applicationName());
        editor.resize(startup.windowSize);
        editor.show();
        return QApplication::exec();
    }
    catch (const std::exception& error)
    {
        QMessageBox::critical(nullptr, QApplication::applicationName(), QString::fromUtf8(error.what()));
        return 1;
    }
}
} // namespace smartflow::desktop
