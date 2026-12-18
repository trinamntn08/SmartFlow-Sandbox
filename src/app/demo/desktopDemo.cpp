#include "desktopDemo.h"
#include "demo.h"
#include "desktopApplication.h"
#include "imageDemo.h"
#include "imageViewerWidget.h"
#include "runtime.h"
#include <smartflow/workflowWorkspaceWidget.h>
#include <smartflow/workspaceData.h>
#include <QPointer>
#include <QScopeGuard>
#include <memory>
#include <utility>

using namespace smartflow;

namespace demo
{
desktop::DesktopWorkspace createDesktopWorkspace(const QString& autosaveFile)
{
    WorkflowWorkspaceWidgetOptions workspaceWidgetOptions;
    demo::addNumberSteps(workspaceWidgetOptions.registry);
    addImageSteps(workspaceWidgetOptions.registry);

    const QString examples{runtime::prefix() + "/examples/"};
    const Object numberGraph{readFile(examples + "number.graph.json")};
    workspaceWidgetOptions.initialWorkflowData = readFile(examples + "number.workspace.json");
    workspaceWidgetOptions.presets.insert("Number scale", numberGraph);
    workspaceWidgetOptions.presets.insert("Image contours", readFile(examples + "image-contours.graph.json"));
    workspaceWidgetOptions.autosaveFile = autosaveFile;

    const QPointer<ImageViewerWidget> viewer{new ImageViewerWidget};
    // The workspace widget can reject the startup document before Qt adopts the Viewer.
    auto discardUnparented = qScopeGuard(
        [&viewer]
        {
            if (viewer && !viewer->parent())
                delete viewer.data();
        });
    workspaceWidgetOptions.viewer = viewer;
    auto workspaceWidget{std::make_unique<WorkflowWorkspaceWidget>(std::move(workspaceWidgetOptions))};
    discardUnparented.dismiss();
    const auto attach = [viewer](WorkflowWorkspaceWidget& workspace)
    {
        if (viewer)
            viewer->attach(workspace);
    };
    return {std::move(workspaceWidget), attach};
}
} // namespace demo
