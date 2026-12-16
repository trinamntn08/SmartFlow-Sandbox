#include "workspaceUi.h"
#include "../workspaceState.h"
#include "canvasWidget.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <utility>

namespace smartflow
{
WorkspaceUi::WorkspaceUi(WorkspaceState& workspaceState, WorkflowWorkspaceWidget& editor, QString viewerTitle,
                         QWidget* viewer, QWidget* results)
    : workspaceState(workspaceState), editor(editor), widgets{viewer, results},
      layout(workspaceState, *this, std::move(viewerTitle)), componentsMenu(workspaceState, *this),
      use(workspaceState, *this), inspection(workspaceState, *this), gantt(workspaceState, *this)
{
}

void WorkspaceUi::refresh(WorkspaceChanges changes)
{
    const bool document{changes.testFlag(WorkspaceChange::Document)};
    const bool useView{changes.testFlag(WorkspaceChange::UseView)};
    const bool selection{changes.testFlag(WorkspaceChange::Selection)};
    const bool canvas{changes.testFlag(WorkspaceChange::Canvas)};
    if (document || useView || changes.testFlag(WorkspaceChange::Panels))
        layout.refreshPanels();
    if (document || canvas)
        layout.refreshZoom();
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
    layout.syncScheduling();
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
    use.discardDrafts();
    inspection.discardDrafts();
}

// The inspector and the Use panel are silenced, and the scheduling controls stop reporting changes.
// The component dialog goes while its callbacks can still run.
void WorkspaceUi::detach()
{
    inspection.silence();
    use.silence();
    if (widgets.componentDialog)
    {
        widgets.componentDialog->disconnect();
        delete widgets.componentDialog.data();
    }
    for (QObject* object : QList<QObject*>{widgets.modeBox, widgets.threadBox, widgets.liveBox, widgets.modeSelector,
                                           widgets.useTool, widgets.useOutput, widgets.runSettingsButton})
        if (object)
            object->blockSignals(true);
}
} // namespace smartflow
