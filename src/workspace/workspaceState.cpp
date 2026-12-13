#include "workspaceState.h"
#include <smartflow/project.h>
#include <QTimer>
#include <utility>

namespace smartflow
{
WorkspaceState::ProjectState::ProjectState(Object workflowData) : document{readProject(std::move(workflowData)), {}}
{
    document.workspace = workspaceOf(document.project);
}

WorkspaceState::WorkspaceState(WorkflowWorkspaceWidget* workspace, WorkflowWorkspaceWidgetOptions startupOptions)
    : ui(workspace), registry(std::move(startupOptions.registry)), presets(std::move(startupOptions.presets)),
      projectState{std::move(startupOptions.initialWorkflowData)}, recovery{startupOptions.autosaveFile},
      workflowLibrary{startupOptions.autosaveFile},
      runState{std::move(startupOptions.context), WorkspaceExecution::boundedExecution(startupOptions.execution),
               startupOptions.liveUpdates},
      editing(*this), execution(*this), files(*this), componentCommands(*this)
{
}

WorkspaceState::~WorkspaceState()
{
    // The widgets outlive this state until QWidget's destructor. Hiding the window can still commit a
    // typed thread count or end the edit of an inspector field, so the widgets and the timer are
    // silenced first.
    if (view)
        view->detach();
    if (runState.liveTimer)
        runState.liveTimer->blockSignals(true);
    execution.stopRuns();
}

void WorkspaceState::showIssue(QString message)
{
    view->showIssue(message);
    if (!message.isEmpty())
        emit ui->diagnostic(message);
}

bool WorkspaceState::refuse(QString message)
{
    projectState.refusal = message;
    showIssue(message);
    return false;
}
} // namespace smartflow
