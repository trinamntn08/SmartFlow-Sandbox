#include "workspaceState.h"
#include <smartflow/project.h>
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
      workflowLibrary{startupOptions.autosaveFile}, editing(*this),
      execution{*this, std::move(startupOptions.context), startupOptions.execution, startupOptions.liveUpdates},
      files(*this), componentCommands(*this)
{
}

WorkspaceState::~WorkspaceState()
{
    // The widgets outlive this state until QWidget's destructor. Hiding the window can still commit a
    // typed thread count or end the edit of an inspector field. Silence those callbacks before
    // execution joins its worker and the state goes away.
    if (view)
        view->detach();
}

Object WorkspaceState::graph() const
{
    return projectState.workspace()["graph"].toObject();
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
