#include "workspaceUi.h"
#include "../../flow/persistence/projectView.h"
#include "../workspaceState.h"
#include "hostSafe.h"
#include "layoutMetrics.h"
#include "widgetHelpers.h"
#include "workspaceBannerWidget.h"
#include "workspaceLogWidget.h"
#include <QPointer>
#include <QShortcut>
#include <QSplitter>
#include <functional>
#include <utility>

namespace smartflow
{
namespace view_keys = detail::project_view;

WorkspaceUi::WorkspaceUi(WorkspaceState& workspaceState, QWidget& workspaceWidget, QString viewerTitle)
    : workspaceState(workspaceState), workspaceWidget(workspaceWidget), componentsMenu(workspaceState, workspaceWidget),
      toolbar(workspaceState, workspaceWidget, componentsMenu), graphPanel(workspaceState, workspaceWidget),
      inspectorPanel(workspaceState, workspaceWidget), usePanel(workspaceState, workspaceWidget),
      ganttPanel(workspaceState, workspaceWidget), viewerPanel(workspaceState.registry),
      dock(
          workspaceWidget, std::move(viewerTitle), [this] { return this->workspaceState.projectState.workspace(); },
          [this](Object next) { this->workspaceState.editing.applyView(std::move(next)); },
          [this] { ganttPanel.refreshLayout(); })
{
}

bool WorkspaceUi::selectFromHost(QString id)
{
    // Rebuilding the inspector for another step would discard the focused draft.
    if (inspectorPanel.hasFocusedDraft() && workspaceState.selectedNode() != id)
        return false;
    return workspaceState.editing.selectNode(std::move(id));
}

void WorkspaceUi::build(QWidget* viewer)
{
    workspaceWidget.setObjectName("SmartFlowWorkspaceWidget");
    workspaceWidget.setAutoFillBackground(true);
    QVBoxLayout* root{widget_helpers::column(&workspaceWidget, metrics::sectionSpacing)};
    root->setSpacing(metrics::sectionSpacing);
    auto logButton{new QPushButton};
    toolbar.build(root, *logButton);
    root->addWidget(new WorkspaceBannerWidget(workspaceState, &workspaceWidget));
    // Keep the log outside the saved layout of graph, Viewer, inspector and Gantt.
    auto split{new QSplitter(Qt::Vertical)};
    split->setChildrenCollapsible(false);
    split->setHandleWidth(metrics::panelGap);
    root->addWidget(split, 1);
    auto contents{new QWidget};
    split->addWidget(contents);
    auto middle{new QHBoxLayout(contents)};
    middle->setContentsMargins(0, 0, 0, 0);
    middle->setSpacing(metrics::panelGap);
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
    QWidget& graph{graphPanel.build(std::move(viewPort), std::move(isViewingPort))};
    QWidget& gantt{ganttPanel.build()};
    QWidget& inspector{inspectorPanel.build()};
    dock.attachPanels({graph, viewerWidget, inspector, gantt});
    logPanel = new WorkspaceLogWidget(workspaceState, *logButton, *split);
    split->setStretchFactor(0, 1);
    connectHistoryShortcuts();
}

void WorkspaceUi::connectHistoryShortcuts()
{
    const auto shortcut{[this](QKeySequence key, WorkspaceHistory::Direction direction)
                        {
                            auto keyShortcut{new QShortcut(key, &workspaceWidget)};
                            keyShortcut->setContext(Qt::WidgetWithChildrenShortcut);
                            QObject::connect(keyShortcut, &QShortcut::activated, &workspaceWidget,
                                             [this, direction] { inspectorPanel.travelFromKeyboard(direction); });
                        }};
    shortcut(QKeySequence::Undo, WorkspaceHistory::Direction::Undo);
    shortcut(QKeySequence::Redo, WorkspaceHistory::Direction::Redo);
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
    const bool closingInspector{changes.testFlag(WorkspaceChange::Panels) && !workspaceState.useMode() &&
                                !workspaceState.projectState.workspace()
                                     .value(view_keys::panelsKey)
                                     .toArray()
                                     .contains(view_keys::inspectorPanel)};
    const QPointer<WorkspaceState> alive{&workspaceState};
    if (switchingMode || closingInspector)
    {
        // A host can delete the workspace from a parameter notification. Publish the draft
        // before hiding its panel, while Qt is clear of the focus change.
        inspectorPanel.commitFocusedParameter();
        if (!alive)
            return;
    }
    graphPanel.refreshCanvas(document, selection || canvas);
    if (document || useView || changes.testFlag(WorkspaceChange::Panels))
    {
        dock.refresh(workspaceState.useMode());
        if (!alive)
            return;
    }
    if (document || canvas)
        graphPanel.refreshZoom();

    const bool canUndo{workspaceState.history.canUndo()};
    const bool canRedo{workspaceState.history.canRedo()};
    graphPanel.refreshHistory(canUndo, canRedo);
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
        inspectorPanel.refreshInspector();
        if (!alive)
            return;
    }
    if (document || selection || useView || changes.testFlag(WorkspaceChange::Panels))
        dock.orderTabs(); // other panels are on screen, or the inspector has new fields
    if (document)
    {
        toolbar.refreshRunButton(issues.isEmpty());
        refreshProgress();
    }
    else
    {
        if (selection)
        {
            inspectorPanel.refreshSelectedRun();
            ganttPanel.refreshSelection();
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
    graphPanel.refreshProgress(snapshot.value("nodes").toObject());
    usePanel.refreshProgress(snapshot);
    toolbar.refreshStatus(snapshot);
    inspectorPanel.refreshSelectedRun();
    // A custom Viewer can synchronously close the workspace.
    const QPointer<WorkspaceState> alive{&workspaceState};
    refreshViewer(snapshot);
    if (alive)
        ganttPanel.refreshGantt();
}

void WorkspaceUi::refreshViewer(const Object& snapshot)
{
    viewerPanel.refresh(workspaceState.activeGraph(), workspaceState.selectedNode(), snapshot);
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
    graphPanel.resetInteraction();
    usePanel.discardDrafts();
    inspectorPanel.discardDrafts();
    viewerPanel.resetSelection();
}

void WorkspaceUi::detach()
{
    if (logPanel)
        logPanel->silence();
    dock.silence();
    toolbar.silence();
    graphPanel.resetInteraction();
    inspectorPanel.silence();
    usePanel.discardDrafts();
    HostSafeControl::silenceAll(workspaceWidget);
    // Close the dialog while the workspace widget and its state still exist.
    componentsMenu.dismissDialog();
}
} // namespace smartflow
