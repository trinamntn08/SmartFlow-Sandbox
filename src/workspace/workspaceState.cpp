#include "workspaceState.h"
#include "../flow/persistence/projectView.h"
#include "workspaceView.h"
#include <smartflow/componentStorage.h>
#include <smartflow/project.h>
#include <QPointer>
#include <utility>

namespace smartflow
{
WorkspaceState::ProjectState::ProjectState(Object workflowData)
    : projectData{detail::readProjectWithNotices(std::move(workflowData), true, &notices)}
{
}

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
      workflowLibrary{startup.autosaveFile}, editing(*this), log(*this),
      execution{*this, std::move(startup.context), startup.execution, startup.liveUpdates}, files(*this),
      componentCommands(*this)
{
    for (Object& preset : presets)
        preset = graphFromFile(std::move(preset));
}

WorkspaceState::RestoreIssues WorkspaceState::restore()
{
    return {recovery.restore(editing), workflowLibrary.restore()};
}

void WorkspaceState::viewsReady(const RestoreIssues& issues)
{
    const QPointer<WorkspaceState> alive{this};
    editing.adoptUseMode();
    recovery.enableWrites();
    emit workspaceUpdated(WorkspaceChange::Document);
    if (alive)
        reportValidation();
    if (alive && !issues.recovery.isEmpty())
        showRecoveryIssue(issues.recovery);
    if (alive && !issues.library.isEmpty())
        showIssue(issues.library);
    if (alive)
        execution.startInitialLiveRun();
}

Object WorkspaceState::activeGraph() const
{
    return projectState.activeGraph();
}

QString WorkspaceState::selectedNode() const
{
    return workspace_view::selection(projectState.workspace());
}

bool WorkspaceState::useMode() const
{
    return workspace_view::useSettings(projectState.project()).value("mode") == "use";
}

void WorkspaceState::storeRecovery()
{
    showRecoveryIssue(recovery.store(projectState.project()));
}

void WorkspaceState::showRecoveryIssue(const QString& issue)
{
    const QPointer<WorkspaceState> alive{this};
    emit recoveryIssueChanged(issue);
    if (alive && !issue.isEmpty())
        emit diagnostic(issue);
}

void WorkspaceState::reportValidation()
{
    showIssues(execution.validationIssues(activeGraph()));
}

void WorkspaceState::notifyRunState()
{
    const QPointer<WorkspaceState> alive{this};
    emit runStateChanged();
    if (alive)
        reportValidation();
}

void WorkspaceState::showIssue(QString message)
{
    showIssues(message.isEmpty() ? QStringList{} : QStringList{std::move(message)});
}

void WorkspaceState::showIssues(const QStringList& issues)
{
    const QStringList displayed{projectState.notices + issues};
    const QPointer<WorkspaceState> alive{this};
    emit issuesChanged(displayed);
    if (alive && !displayed.isEmpty())
        emit diagnostic(displayed.size() == 1 ? displayed.first() : displayed.join('\n'));
}

bool WorkspaceState::refuse(QString message, QString* reason)
{
    if (reason)
        *reason = message;
    showIssue(std::move(message));
    return false;
}
} // namespace smartflow
