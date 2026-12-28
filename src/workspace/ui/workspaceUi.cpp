#include "workspaceUi.h"
#include "../../flow/persistence/projectView.h"
#include "../workspaceState.h"
#include "widgetHelpers.h"
#include "workspaceBannerWidget.h"
#include "workspaceLogWidget.h"
#include <smartflow/workflowWorkspaceWidget.h>
#include <QPointer>
#include <QShortcut>
#include <QSplitter>
#include <functional>
#include <utility>

namespace smartflow
{
namespace view_keys = detail::project_view;

WorkspaceUi::WorkspaceUi(WorkspaceState& workspaceState, WorkflowWorkspaceWidget& workspaceWidget, QString viewerTitle)
    : workspaceState(workspaceState), componentsMenu(workspaceState, workspaceWidget),
      toolbar(workspaceState, workspaceWidget, componentsMenu), pipelineGraphPanel(workspaceState, workspaceWidget),
      stepInspectorPanel(workspaceState, workspaceWidget), usePanel(workspaceState, workspaceWidget),
      executionGanttPanel(workspaceState, workspaceWidget), viewerPanel(workspaceState.registry),
      dock(
          workspaceWidget, std::move(viewerTitle), [this] { return this->workspaceState.projectState.workspace(); },
          [this](Object next) { this->workspaceState.editing.applyView(std::move(next)); },
          [this] { executionGanttPanel.refreshLayout(); })
{
}

bool WorkspaceUi::selectFromHost(QString id)
{
    // Rebuilding the inspector for another step would discard the focused draft.
    if (stepInspectorPanel.hasFocusedDraft() &&
        workspaceState.projectState.workspace().value(view_keys::selectionKey).toString() != id)
        return false;
    return workspaceState.editing.selectNode(std::move(id));
}

void WorkspaceUi::build(QWidget& workspaceWidget, QWidget* viewer)
{
    workspaceWidget.setObjectName("SmartFlowWorkspaceWidget");
    workspaceWidget.setAutoFillBackground(true);
    QVBoxLayout* root{widget_helpers::column(&workspaceWidget, 8)};
    root->setSpacing(8);
    auto logButton{new QPushButton};
    toolbar.build(root, *logButton);
    root->addWidget(new WorkspaceBannerWidget(workspaceState, &workspaceWidget));
    // Keep the log outside the saved layout of graph, Viewer, inspector and timeline.
    auto split{new QSplitter(Qt::Vertical)};
    split->setChildrenCollapsible(false);
    split->setHandleWidth(7);
    root->addWidget(split, 1);
    auto contents{new QWidget};
    split->addWidget(contents);
    auto middle{new QHBoxLayout(contents)};
    middle->setContentsMargins(0, 0, 0, 0);
    middle->setSpacing(7);
    dock.build(middle);
    usePanel.build(middle);
    QWidget& viewerWidget{viewerPanel.viewerOrDefault(viewer)};
    std::function<void(const ViewerPort&)> viewPort;
    std::function<bool(const QString&, const ViewerPort&)> isViewingPort;
    if (viewerPanel.supportsPorts())
    {
        viewPort = [this](const ViewerPort& port)
        {
            viewerPanel.choosePort(port);
            refreshViewer(workspaceState.execution.report());
        };
        isViewingPort = [this](const QString& nodeId, const ViewerPort& port)
        { return viewerPanel.isViewingPort(nodeId, port); };
    }
    QWidget& graph{pipelineGraphPanel.build(std::move(viewPort), std::move(isViewingPort))};
    QWidget& timeline{executionGanttPanel.build()};
    QWidget& inspector{stepInspectorPanel.build()};
    dock.attachPanels({graph, viewerWidget, inspector, timeline});
    logPanel = new WorkspaceLogWidget(workspaceState, *logButton, *split);
    split->setStretchFactor(0, 1);
    connectHistoryShortcuts(workspaceWidget);
}

void WorkspaceUi::connectHistoryShortcuts(QWidget& workspaceWidget)
{
    const auto shortcut{[this, &workspaceWidget](QKeySequence key, bool back)
                        {
                            auto keyShortcut{new QShortcut(key, &workspaceWidget)};
                            keyShortcut->setContext(Qt::WidgetWithChildrenShortcut);
                            QObject::connect(keyShortcut, &QShortcut::activated, &workspaceWidget,
                                             [this, back] { stepInspectorPanel.travelFromKeyboard(back); });
                        }};
    shortcut(QKeySequence::Undo, true);
    shortcut(QKeySequence::Redo, false);
}

void WorkspaceUi::refresh(WorkspaceChanges changes)
{
    if (changes == WorkspaceChanges{WorkspaceChange::GraphList})
    {
        toolbar.refreshGraphMenu();
        return;
    }
    const bool document{changes.testFlag(WorkspaceChange::Document)};
    const bool useView{changes.testFlag(WorkspaceChange::UseView)};
    const bool selection{changes.testFlag(WorkspaceChange::Selection)};
    const bool canvas{changes.testFlag(WorkspaceChange::Canvas)};
    const bool switchingMode{useView && workspaceState.useMode() != dock.showingUseMode()};
    const bool closingInspector{
        changes.testFlag(WorkspaceChange::Panels) && !workspaceState.useMode() &&
        !workspaceState.projectState.workspace().value("panels").toArray().contains("inspector")};
    const QPointer<WorkspaceState> alive{&workspaceState};
    if (switchingMode || closingInspector)
    {
        // A host can delete the workspace from a parameter notification. Publish the draft
        // before hiding its panel, while Qt is clear of the focus change.
        stepInspectorPanel.commitFocusedParameter();
        if (!alive)
            return;
    }
    pipelineGraphPanel.refreshCanvas(document, selection || canvas);
    if (document || useView || changes.testFlag(WorkspaceChange::Panels))
    {
        dock.refresh(workspaceState.useMode());
        if (!alive)
            return;
    }
    if (document || canvas)
        pipelineGraphPanel.refreshZoom();

    const bool canUndo{workspaceState.history.canUndo()};
    const bool canRedo{workspaceState.history.canRedo()};
    pipelineGraphPanel.refreshHistory(canUndo, canRedo);
    usePanel.refreshHistory(canUndo, canRedo);
    if (document || useView)
        toolbar.refreshMenus();
    else if (changes.testFlag(WorkspaceChange::GraphList))
        toolbar.refreshGraphMenu();
    if (document || selection || changes.testFlag(WorkspaceChange::ComponentLibrary))
        componentsMenu.refreshComponents();

    const QStringList issues{workspaceState.execution.validationIssues(workspaceState.activeGraph())};
    if (document || useView)
    {
        toolbar.refreshMode(workspaceState.useMode());
        usePanel.refreshUse(issues);
    }
    if (document || selection)
    {
        logPanel->refreshSelection();
        stepInspectorPanel.refreshInspector();
        if (!alive)
            return;
    }
    if (document)
    {
        toolbar.refreshRunButton(issues.isEmpty());
        refreshProgress();
    }
    else
    {
        if (selection)
        {
            stepInspectorPanel.refreshSelectedRun();
            executionGanttPanel.refreshSelection();
            refreshViewer(workspaceState.execution.report());
            if (!alive)
                return;
        }
        if (useView)
            usePanel.refreshProgress(workspaceState.execution.report());
    }
}

void WorkspaceUi::refreshRunState()
{
    const QStringList issues{workspaceState.execution.validationIssues(workspaceState.activeGraph())};
    toolbar.refreshRunButton(issues.isEmpty());
    refreshProgress();
}

void WorkspaceUi::refreshProgress()
{
    const Object snapshot{workspaceState.execution.report()};
    pipelineGraphPanel.refreshProgress(snapshot.value("nodes").toObject());
    usePanel.refreshProgress(snapshot);
    toolbar.refreshStatus(snapshot);
    stepInspectorPanel.refreshSelectedRun();
    // A custom Viewer can synchronously close the workspace.
    const QPointer<WorkspaceState> alive{&workspaceState};
    refreshViewer(snapshot);
    if (alive)
        executionGanttPanel.refreshGantt();
}

void WorkspaceUi::refreshViewer(const Object& snapshot)
{
    const QString nodeId{workspaceState.projectState.workspace().value("selection").toString()};
    viewerPanel.refresh(workspaceState.activeGraph(), nodeId, snapshot);
}

void WorkspaceUi::refreshMenus()
{
    toolbar.refreshMenus();
}

void WorkspaceUi::syncScheduling()
{
    toolbar.syncScheduling();
}

void WorkspaceUi::discardDrafts()
{
    pipelineGraphPanel.resetInteraction();
    usePanel.discardDrafts();
    stepInspectorPanel.discardDrafts();
    viewerPanel.resetSelection();
}

void WorkspaceUi::detach()
{
    if (logPanel)
        logPanel->silence();
    dock.silence();
    toolbar.silence();
    pipelineGraphPanel.resetInteraction();
    stepInspectorPanel.silence();
    usePanel.silence();
    // Close the dialog while the workspace widget and its state still exist.
    componentsMenu.dismissDialog();
}
} // namespace smartflow
