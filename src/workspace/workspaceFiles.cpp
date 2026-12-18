#include "workspaceFiles.h"
#include "workspaceState.h"
#include <smartflow/workspaceData.h>
#include <QFileInfo>
#include <QPointer>
#include <exception>
#include <utility>

namespace smartflow
{
WorkspaceFiles::WorkspaceFiles(WorkspaceState& workspaceState) : workspaceState(workspaceState) {}

WorkspaceFiles::RestoreIssues WorkspaceFiles::restoreFiles()
{
    return {workspaceState.recovery.restore(workspaceState.editing), workspaceState.workflowLibrary.restore()};
}

void WorkspaceFiles::showRecoveryIssue(const QString& issue)
{
    const QPointer<WorkspaceState> alive{&workspaceState};
    emit workspaceState.recoveryIssueChanged(issue);
    if (alive && !issue.isEmpty())
        emit alive->diagnostic(issue);
}

void WorkspaceFiles::store()
{
    showRecoveryIssue(workspaceState.recovery.store(workspaceState.projectState.project()));
}

// Open accepts a project, workspace or graph. Import accepts a graph and names it in the workflow library.
void WorkspaceFiles::open(const QString& path, bool any)
{
    if (path.isEmpty())
        return;
    try
    {
        Object data{readFile(path)};
        if (any)
            workspaceState.editing.load(std::move(data));
        else
            workspaceState.editing.importWorkflow(std::move(data), QFileInfo(path).completeBaseName());
    }
    catch (const std::exception& e)
    {
        workspaceState.showIssue(QString::fromUtf8(e.what()));
    }
}

WorkspaceFiles::Export WorkspaceFiles::exportChoice(bool workspace) const
{
    Export choice{workspace, workspaceState.activeGraph()};
    choice.name = choice.graph["id"].toString();
    choice.preset = !workspaceState.presets.key(choice.graph).isEmpty();
    const QString savedName{workspaceState.workflowLibrary.entries().key(choice.graph)};
    if (!workspace && !savedName.isEmpty())
        choice.name = savedName;
    choice.askName = !workspace && !choice.preset && savedName.isEmpty();
    return choice;
}

void WorkspaceFiles::save(const QString& path, const Export& choice)
{
    if (path.isEmpty())
        return;
    try
    {
        writeFile(path, choice.workspace ? workspaceState.projectState.workspace() : choice.graph);
    }
    catch (const std::exception& e)
    {
        workspaceState.showIssue(QString::fromUtf8(e.what()));
        return;
    }
    if (choice.workspace || choice.preset)
        return;
    bool changed{false};
    try
    {
        changed = workspaceState.workflowLibrary.remember(choice.name, choice.graph);
    }
    catch (const std::exception& e)
    {
        workspaceState.showIssue(QString("Graph exported. Could not update its workflow library entry: ") +
                                 QString::fromUtf8(e.what()));
        return;
    }
    if (changed)
        emit workspaceState.workflowExported();
}

void WorkspaceFiles::saveProject(const QString& path)
{
    if (path.isEmpty())
        return;
    try
    {
        writeFile(path, workspaceState.projectState.project());
    }
    catch (const std::exception& e)
    {
        workspaceState.showIssue(QString::fromUtf8(e.what()));
    }
}
} // namespace smartflow
