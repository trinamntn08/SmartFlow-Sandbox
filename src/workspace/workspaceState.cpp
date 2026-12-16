#include "workspaceState.h"
#include <smartflow/project.h>
#include <smartflow/workflowWorkspaceWidget.h>
#include <QPointer>
#include <utility>

namespace smartflow
{
WorkspaceState::ProjectState::ProjectState(Object workflowData) : document{readProject(std::move(workflowData)), {}}
{
    document.workspace = workspaceOf(document.project);
}

WorkspaceState::WorkspaceState(WorkflowWorkspaceWidgetOptions startupOptions)
    : registry(std::move(startupOptions.registry)), presets(std::move(startupOptions.presets)),
      projectState{std::move(startupOptions.initialWorkflowData)}, recovery{startupOptions.autosaveFile},
      workflowLibrary{startupOptions.autosaveFile}, editing(*this),
      execution{*this, std::move(startupOptions.context), startupOptions.execution, startupOptions.liveUpdates},
      files(*this), componentCommands(*this)
{
}

Object WorkspaceState::graph() const
{
    return projectState.workspace()["graph"].toObject();
}

bool WorkspaceState::useMode() const
{
    return viewValue(projectState.project(), "use").toObject().value("mode") == "use";
}

void WorkspaceState::showIssue(QString message)
{
    const QPointer<WorkspaceState> alive{this};
    emit issueChanged(message);
    if (alive && !message.isEmpty())
        emit diagnostic(message);
}

bool WorkspaceState::refuse(QString message, QString* reason)
{
    if (reason)
        *reason = message;
    showIssue(std::move(message));
    return false;
}
} // namespace smartflow
