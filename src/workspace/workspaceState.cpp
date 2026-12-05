#include "workspaceState.h"
#include <smartflow/workflowProject.h>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <utility>

namespace smartflow
{
WorkspaceState::ProjectState::ProjectState(Object workflowData)
    : project(readProject(std::move(workflowData))), activeWorkspace(workspaceOf(project))
{
}

WorkspaceState::WorkspaceState(WorkspaceWidget* workspace, WorkspaceWidgetOptions startupOptions)
    : ui(workspace), registry(std::move(startupOptions.registry)), presets(std::move(startupOptions.presets)),
      autosaveFile(std::move(startupOptions.autosaveFile)), projectState{std::move(startupOptions.initialWorkflowData)},
      runState{std::move(startupOptions.context), WorkspaceExecution::boundedExecution(startupOptions.execution),
               startupOptions.liveUpdates},
      widgets{std::move(startupOptions.viewerTitle), startupOptions.viewer, startupOptions.results}, editing(*this),
      execution(*this), files(*this), layout(*this), componentsMenu(*this), componentCommands(*this), use(*this),
      inspection(*this), gantt(*this)
{
}

WorkspaceState::~WorkspaceState()
{
    // The widgets outlive this state until QWidget's destructor. Hiding the window can still commit a
    // typed thread count or end the edit of an inspector field, so the scheduling controls, the timer
    // the inspector and the Use panel are silenced first. The dialog goes while its callbacks can
    // still run.
    if (widgets.inspectorLive)
        *widgets.inspectorLive = false;
    if (widgets.useLive)
        *widgets.useLive = false;
    if (widgets.componentDialog)
    {
        widgets.componentDialog->disconnect();
        delete widgets.componentDialog.data();
    }
    for (QObject* object :
         QList<QObject*>{widgets.modeBox, widgets.threadBox, widgets.liveBox, runState.liveTimer, widgets.modeSelector,
                         widgets.useTool, widgets.useOutput, widgets.runSettingsButton})
        if (object)
            object->blockSignals(true);
    execution.stopRuns();
}

void WorkspaceState::showIssue(QString message)
{
    widgets.banner->setText(message);
    widgets.banner->setVisible(!message.isEmpty());
    if (!message.isEmpty())
        emit ui->diagnostic(message);
}

bool WorkspaceState::refuse(QString message)
{
    refusal = message;
    showIssue(message);
    return false;
}
} // namespace smartflow
