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
    WorkflowWorkspaceWidgetOptions editorOptions;
    demo::addNumberSteps(editorOptions.registry);
    addImageSteps(editorOptions.registry);

    const QString examples{runtime::prefix() + "/examples/"};
    const Object numberGraph{readFile(examples + "number.graph.json")};
    editorOptions.initialWorkflowData = readFile(examples + "number.workspace.json");
    editorOptions.presets.insert("Number scale", numberGraph);
    editorOptions.presets.insert("Image contours", readFile(examples + "image-contours.graph.json"));
    editorOptions.autosaveFile = autosaveFile;

    const QPointer<ImageViewerWidget> viewer{new ImageViewerWidget(editorOptions.registry)};
    // The editor can reject the startup document before Qt adopts the Viewer.
    auto discardUnparented = qScopeGuard(
        [&viewer]
        {
            if (viewer && !viewer->parent())
                delete viewer.data();
        });
    editorOptions.viewer = viewer;
    auto editor{std::make_unique<WorkflowWorkspaceWidget>(std::move(editorOptions))};
    discardUnparented.dismiss();
    const auto attach = [viewer](WorkflowWorkspaceWidget& workspace)
    {
        if (viewer)
            viewer->attach(workspace);
    };
    return {std::move(editor), attach};
}
} // namespace demo
