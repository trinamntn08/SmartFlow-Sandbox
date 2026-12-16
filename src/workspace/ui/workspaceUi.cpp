#include "workspaceUi.h"
#include "../workspaceState.h"
#include "canvasWidget.h"
#include "widgetHelpers.h"
#include <smartflow/workflowWorkspaceWidget.h>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <utility>

namespace smartflow
{
WorkspaceUi::WorkspaceUi(WorkspaceState& workspaceState, WorkflowWorkspaceWidget& editor, QString viewerTitle,
                         QWidget* viewer, QWidget* results)
    : workspaceState(workspaceState), editor(editor), widgets{viewer, results}, layout(workspaceState, *this),
      dock(
          editor, std::move(viewerTitle), [this] { return this->workspaceState.projectState.workspace(); },
          [this](Object next) { this->workspaceState.editing.apply(std::move(next)); },
          [this] { gantt.refreshLayout(); }),
      runSettings(workspaceState.execution, editor), componentsMenu(workspaceState, *this), use(workspaceState, *this),
      inspection(workspaceState, *this), gantt(workspaceState, *this)
{
}

void WorkspaceUi::attachPanels()
{
    widgets.inspector = new QScrollArea;
    widgets.inspector->setFrameShape(QFrame::NoFrame);
    widgets.inspector->setWidgetResizable(true);
    if (!widgets.hostViewer)
    {
        widgets.defaultViewer = new QLabel;
        widgets.defaultViewer->setAlignment(Qt::AlignCenter);
        widgets.defaultViewer->setTextFormat(Qt::PlainText);
        widgets.defaultViewer->setWordWrap(true);
        widgets.defaultViewer->setObjectName("resultValue");
        widget_helpers::emphasize(*widgets.defaultViewer);
    }
    if (!widgets.hostResults)
    {
        widgets.defaultResults = new QLabel;
        widgets.defaultResults->setAlignment(Qt::AlignTop);
        widgets.defaultResults->setTextFormat(Qt::PlainText);
        widgets.defaultResults->setMargin(14);
        widgets.defaultResults->setWordWrap(true);
    }
    QWidget* viewer{widgets.hostViewer ? widgets.hostViewer : widgets.defaultViewer};
    QWidget* results{widgets.hostResults ? widgets.hostResults : widgets.defaultResults};
    dock.attachPanels({*widgets.graphPanel, *viewer, *widgets.inspector, *widgets.ganttPanel, *results});
}

void WorkspaceUi::refresh(WorkspaceChanges changes)
{
    if (changes == WorkspaceChanges{WorkspaceChange::GraphList})
    {
        layout.refreshGraphMenu();
        return;
    }
    const bool document{changes.testFlag(WorkspaceChange::Document)};
    const bool useView{changes.testFlag(WorkspaceChange::UseView)};
    const bool selection{changes.testFlag(WorkspaceChange::Selection)};
    const bool canvas{changes.testFlag(WorkspaceChange::Canvas)};
    if (document || useView || changes.testFlag(WorkspaceChange::Panels))
        dock.refresh(workspaceState.useMode());
    if (document || canvas)
        layout.refreshZoom();
    if (document)
        widgets.canvas->refreshInteraction();
    if (!document && (selection || canvas))
        widgets.canvas->update();

    const bool canUndo{workspaceState.history.canUndo()};
    const bool canRedo{workspaceState.history.canRedo()};
    widgets.undoButton->setEnabled(canUndo);
    widgets.redoButton->setEnabled(canRedo);
    widgets.useUndo->setEnabled(canUndo);
    widgets.useRedo->setEnabled(canRedo);
    if (document || useView)
        layout.refreshMenus();
    else if (changes.testFlag(WorkspaceChange::GraphList))
        layout.refreshGraphMenu();
    if (document || selection || changes.testFlag(WorkspaceChange::ComponentLibrary))
        componentsMenu.refreshComponents();

    const QString issue{workspaceState.execution.validationMessage(workspaceState.graph())};
    if (document || useView)
        use.refreshUse(issue);
    if (document || selection)
        inspection.refreshInspector();
    if (document)
    {
        layout.refreshRunButton(issue);
        refreshProgress();
    }
    else
    {
        if (selection)
        {
            inspection.refreshSelectedRun();
            gantt.refreshSelection();
        }
        if (useView)
            inspection.refreshUseRun();
    }
    workspaceState.showIssue(issue);
}

void WorkspaceUi::refreshRunState()
{
    const QString issue{workspaceState.execution.validationMessage(workspaceState.graph())};
    layout.refreshRunButton(issue);
    refreshProgress();
    workspaceState.showIssue(issue);
}

void WorkspaceUi::refreshProgress()
{
    inspection.refreshRun();
    gantt.refreshGantt();
}

void WorkspaceUi::refreshMenus()
{
    layout.refreshMenus();
}

void WorkspaceUi::syncScheduling()
{
    runSettings.sync();
}

void WorkspaceUi::showIssue(const QString& message)
{
    currentIssue = message;
    refreshBanner();
}

void WorkspaceUi::showRecoveryIssue(const QString& message)
{
    recoveryIssue = message;
    refreshBanner();
}

void WorkspaceUi::refreshBanner()
{
    QString message{currentIssue};
    if (!message.isEmpty() && !recoveryIssue.isEmpty())
        message += '\n';
    message += recoveryIssue;
    widgets.banner->setText(message);
    widgets.banner->setVisible(!message.isEmpty());
}

void WorkspaceUi::discardDrafts()
{
    widgets.canvas->resetInteraction();
    use.discardDrafts();
    inspection.discardDrafts();
}

// The inspector and the Use panel are silenced, and the scheduling controls stop reporting changes.
// The component dialog goes while its callbacks can still run.
void WorkspaceUi::detach()
{
    dock.silence();
    runSettings.silence();
    if (widgets.canvas)
        widgets.canvas->resetInteraction();
    inspection.silence();
    use.silence();
    if (widgets.componentDialog)
    {
        widgets.componentDialog->disconnect();
        delete widgets.componentDialog.data();
    }
    for (QObject* object : QList<QObject*>{widgets.modeSelector, widgets.useTool, widgets.useOutput})
        if (object)
            object->blockSignals(true);
}
} // namespace smartflow
