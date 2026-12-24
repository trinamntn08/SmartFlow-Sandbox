#include "workspaceFiles.h"
#include "workspaceState.h"
#include <smartflow/workspaceData.h>
#include <QFileInfo>
#include <exception>
#include <utility>

namespace smartflow
{
WorkspaceFiles::WorkspaceFiles(WorkspaceState& workspaceState) : workspaceState(workspaceState) {}

void WorkspaceFiles::open(const QString& path)
{
    if (path.isEmpty())
        return;
    try
    {
        workspaceState.editing.load(readFile(path));
    }
    catch (const std::exception& e)
    {
        workspaceState.showIssue(QString::fromUtf8(e.what()));
    }
}

void WorkspaceFiles::importWorkflow(const QString& path)
{
    if (path.isEmpty())
        return;
    try
    {
        workspaceState.editing.importWorkflow(readFile(path), QFileInfo(path).completeBaseName());
    }
    catch (const std::exception& e)
    {
        workspaceState.showIssue(QString::fromUtf8(e.what()));
    }
}

WorkspaceFiles::Export WorkspaceFiles::exportGraph() const
{
    return exportChoice(false);
}

WorkspaceFiles::Export WorkspaceFiles::exportWorkspace() const
{
    return exportChoice(true);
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
