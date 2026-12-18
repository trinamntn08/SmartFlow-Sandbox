#include "workspaceUi.h"
#include "../workspaceState.h"
#include "widgetHelpers.h"
#include "workspaceBannerWidget.h"
#include <smartflow/workflowWorkspaceWidget.h>
#include <QPointer>
#include <QShortcut>
#include <functional>
#include <utility>

namespace smartflow
{
WorkspaceUi::WorkspaceUi(WorkspaceState& workspaceState, WorkflowWorkspaceWidget& workspaceWidget, QString viewerTitle)
    : workspaceState(workspaceState), componentsMenu(workspaceState, workspaceWidget),
      toolbar(workspaceState, workspaceWidget, componentsMenu), pipelineGraphPanel(workspaceState, workspaceWidget),
      stepInspectorPanel(workspaceState, workspaceWidget),
      usePanel(workspaceState, workspaceWidget, stepInspectorPanel),
      executionGanttPanel(workspaceState, workspaceWidget),
      viewerPanel(workspaceState.registry),
      dock(
          workspaceWidget, std::move(viewerTitle), [this] { return this->workspaceState.projectState.workspace(); },
          [this](Object next) { this->workspaceState.editing.apply(std::move(next)); },
          [this] { executionGanttPanel.refreshLayout(); })
{
}

void WorkspaceUi::build(QWidget& workspaceWidget, QWidget* viewer)
{
    workspaceWidget.setObjectName("SmartFlowWorkspaceWidget");
    workspaceWidget.setAutoFillBackground(true);
    // Build the shell and file actions before restoring the saved project and panels.
    QVBoxLayout* root{widget_helpers::column(&workspaceWidget, 8)};
    root->setSpacing(8);
    toolbar.build(root);
    root->addWidget(new WorkspaceBannerWidget(workspaceState, &workspaceWidget));
    const WorkspaceFiles::RestoreIssues issues{workspaceState.files.restoreFiles()};
    auto middle{new QHBoxLayout};
    middle->setContentsMargins(0, 0, 0, 0);
    middle->setSpacing(7);
    root->addLayout(middle, 1);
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
    connectHistoryShortcuts(workspaceWidget);
    workspaceState.projectState.announcedUse = workspaceState.useMode(); // the initial mode is not a change
    workspaceState.recovery.enableWrites();
    refresh(WorkspaceChange::Document);
    if (!issues.recovery.isEmpty())
        workspaceState.files.showRecoveryIssue(issues.recovery);
    if (!issues.library.isEmpty())
        workspaceState.showIssue(issues.library);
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
    if (useView && workspaceState.useMode() != dock.showingUseMode())
    {
        // A host can delete the workspace from a parameter notification. Publish the draft
        // before hiding its panel, while Qt is clear of the focus change.
        const QPointer<WorkspaceState> alive{&workspaceState};
        stepInspectorPanel.commitFocusedParameter();
        if (!alive)
            return;
    }
    pipelineGraphPanel.refreshCanvas(document, selection || canvas);
    if (document || useView || changes.testFlag(WorkspaceChange::Panels))
        dock.refresh(workspaceState.useMode());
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

    const QString issue{workspaceState.execution.graphValidationError(workspaceState.activeGraph())};
    if (document || useView)
    {
        toolbar.refreshMode(workspaceState.useMode());
        usePanel.refreshUse(issue);
    }
    if (document || selection)
        stepInspectorPanel.refreshInspector();
    if (document)
    {
        toolbar.refreshRunButton(issue);
        refreshProgress();
    }
    else
    {
        if (selection)
        {
            stepInspectorPanel.refreshSelectedRun();
            executionGanttPanel.refreshSelection();
            refreshViewer(workspaceState.execution.report());
        }
        if (useView)
            usePanel.refreshProgress(workspaceState.execution.report());
    }
    workspaceState.showIssue(issue);
}

void WorkspaceUi::refreshRunState()
{
    const QString issue{workspaceState.execution.graphValidationError(workspaceState.activeGraph())};
    toolbar.refreshRunButton(issue);
    refreshProgress();
    workspaceState.showIssue(issue);
}

void WorkspaceUi::refreshProgress()
{
    const Object snapshot{workspaceState.execution.report()};
    pipelineGraphPanel.refreshProgress(snapshot.value("nodes").toObject());
    usePanel.refreshProgress(snapshot);
    toolbar.refreshStatus(snapshot);
    stepInspectorPanel.refreshSelectedRun();
    refreshViewer(snapshot);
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
    dock.silence();
    toolbar.silence();
    pipelineGraphPanel.resetInteraction();
    stepInspectorPanel.silence();
    usePanel.silence();
    // Close the dialog while the workspace widget and its state still exist.
    componentsMenu.dismissDialog();
}
} // namespace smartflow
