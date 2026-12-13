#include "desktopDemo.h"
#include "demo.h"
#include "desktopApplication.h"
#include "imageDemo.h"
#include "imageViewerWidget.h"
#include "runtime.h"
#include <smartflow/workflowWorkspaceWidget.h>
#include <smartflow/workspaceData.h>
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

    ImageViewerWidget* viewer{new ImageViewerWidget(editorOptions.registry)};
    editorOptions.viewer = viewer;
    auto editor{std::make_unique<WorkflowWorkspaceWidget>(std::move(editorOptions))};
    return {std::move(editor), [viewer](WorkflowWorkspaceWidget& workspace) { viewer->attach(workspace); }};
}
} // namespace demo
