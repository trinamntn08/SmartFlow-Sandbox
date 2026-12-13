#include "workspaceFiles.h"
#include "workspaceState.h"
#include <smartflow/workspaceData.h>
#include <QFileInfo>
#include <exception>
#include <utility>

namespace smartflow
{
WorkspaceFiles::WorkspaceFiles(WorkspaceState& workspaceState) : workspaceState(workspaceState) {}

QString WorkspaceFiles::restoreFiles()
{
    const QString recoveryIssue{workspaceState.recovery.restore(workspaceState.editing)};
    const QString libraryIssue{workspaceState.workflowLibrary.restore()};
    return libraryIssue.isEmpty() ? recoveryIssue : libraryIssue;
}

void WorkspaceFiles::store()
{
    const QString issue{workspaceState.recovery.store(workspaceState.projectState.project())};
    workspaceState.view->showRecoveryIssue(issue);
    if (!issue.isEmpty())
        emit workspaceState.ui->diagnostic(issue);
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
    Export choice{workspace, workspaceState.ui->graph()};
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
        if (!choice.workspace && !choice.preset)
            workspaceState.workflowLibrary.remember(choice.name, choice.graph);
        workspaceState.view->refreshMenus();
    }
    catch (const std::exception& e)
    {
        workspaceState.showIssue(QString::fromUtf8(e.what()));
    }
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
