#include "workspaceState.h"
#include "../flow/persistence/projectView.h"
#include <smartflow/project.h>
#include <QPointer>
#include <utility>

namespace smartflow
{
WorkspaceState::ProjectState::ProjectState(Object workflowData) : projectData{readProject(std::move(workflowData))} {}

Object WorkspaceState::ProjectState::activeGraphForProject(const Object& project)
{
    const auto id{project.value("workspace").toObject().value("active").toString()};
    for (const QJsonValue& value : project.value("graphs").toArray())
    {
        const auto graph{value.toObject()};
        if (graph.value("id") == id)
            return graph;
    }
    return {};
}

Object WorkspaceState::ProjectState::workspaceForProject(const Object& project)
{
    // The retained project already contains the validated graph and its workspace defaults.
    return detail::storedWorkspace(project, activeGraphForProject(project));
}

Object WorkspaceState::ProjectState::workspace() const
{
    return workspaceForProject(projectData);
}

Object WorkspaceState::ProjectState::activeGraph() const
{
    return activeGraphForProject(projectData);
}

WorkspaceState::WorkspaceState(WorkspaceStartup startup)
    : registry(std::move(startup.registry)), presets(std::move(startup.presets)),
      projectState{std::move(startup.workflowData)}, recovery{startup.autosaveFile},
      workflowLibrary{startup.autosaveFile}, editing(*this),
      execution{*this, std::move(startup.context), startup.execution, startup.liveUpdates}, files(*this),
      componentCommands(*this)
{
}

Object WorkspaceState::activeGraph() const
{
    return projectState.activeGraph();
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
