#include "desktopApplication.h"
#include "demo.h"
#include "desktopOptions.h"
#include "imageViewerWidget.h"
#include <smartflow/workflowWorkspaceWidget.h>
#include <smartflow/workspaceData.h>
#include <QApplication>
#include <QIcon>
#include <QMessageBox>
#include <exception>
#include <utility>

using namespace smartflow;

namespace demo
{
namespace
{
WorkflowWorkspaceWidgetOptions configureDemo()
{
    WorkflowWorkspaceWidgetOptions editorOptions;
    editorOptions.registry = registry();
    addImageSteps(editorOptions.registry);

    const QString examples{prefix() + "/examples/"};
    const Object numberGraph{readFile(examples + "number.graph.json")};
    editorOptions.initialWorkflowData = readFile(examples + "number.workspace.json");
    editorOptions.presets.insert("Number scale", numberGraph);
    editorOptions.presets.insert("Image contours", readFile(examples + "image-contours.graph.json"));
    return editorOptions;
}
} // namespace

void initializeDesktop()
{
    QApplication::setApplicationName("SmartFlow Sandbox");
    QApplication::setOrganizationName("SmartFlow");
    QApplication::setWindowIcon(QIcon(":/icons/smartflow.png"));
}

int launchDemo(const DesktopOptions& startup)
{
    try
    {
        WorkflowWorkspaceWidgetOptions editorOptions{configureDemo()};
        editorOptions.autosaveFile = startup.autosaveFile;
        ImageViewerWidget* viewer{new ImageViewerWidget(editorOptions.registry)};
        editorOptions.viewer = viewer;

        WorkflowWorkspaceWidget editor{std::move(editorOptions)};
        if (!startup.file.isEmpty())
            editor.loadDocument(readFile(startup.file));
        if (startup.useMode)
            editor.setUseMode(true);
        viewer->attach(editor);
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
} // namespace demo
