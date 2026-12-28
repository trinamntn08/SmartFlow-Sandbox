#include "workspaceFileDialogs.h"
#include "../workspaceState.h"
#include <smartflow/componentStorage.h>
#include <smartflow/workspaceData.h>
#include <QFileDialog>
#include <QInputDialog>
#include <QPointer>
#include <exception>

namespace smartflow
{
// The host can close the workspace while a dialog is open. The workspace state and the object that opened the dialog
// go with it, so these functions use neither, and answer with an empty path.
static QString pathToOpen(QWidget& workspaceWidget, const QString& title)
{
    const QPointer<QWidget> owner{&workspaceWidget};
    const QString path{QFileDialog::getOpenFileName(owner, title, {}, "JSON (*.json)")};
    return owner ? path : QString{};
}

static QString pathToSave(QWidget& workspaceWidget, const QString& title, const QString& suggestion)
{
    const QPointer<QWidget> owner{&workspaceWidget};
    const QString path{QFileDialog::getSaveFileName(owner, title, suggestion, "JSON (*.json)")};
    return owner ? path : QString{};
}

WorkspaceFileDialogs::WorkspaceFileDialogs(WorkspaceState& workspaceState, QWidget& workspaceWidget)
    : workspaceState(workspaceState), workspaceWidget(workspaceWidget)
{
}

void WorkspaceFileDialogs::open()
{
    const QString path{pathToOpen(workspaceWidget, "Open project, workspace or graph")};
    if (!path.isEmpty())
        workspaceState.files.open(path);
}

void WorkspaceFileDialogs::saveProject()
{
    const QString id{workspaceState.projectState.project()["id"].toString()};
    const QString path{pathToSave(workspaceWidget, "Save project", id + ".project.json")};
    if (!path.isEmpty())
        workspaceState.files.saveProject(path);
}

void WorkspaceFileDialogs::exportWorkspace()
{
    const WorkspaceFiles::Export choice{workspaceState.files.exportWorkspace()};
    const QString path{pathToSave(workspaceWidget, "Export workspace", choice.name + ".workspace.json")};
    if (!path.isEmpty())
        workspaceState.files.save(path, choice);
}

void WorkspaceFileDialogs::exportDiagnostics()
{
    const QString path{pathToSave(workspaceWidget, "Export run diagnostics", "run.json")};
    if (!path.isEmpty())
    {
        try
        {
            Object report{workspaceState.execution.report()};
            if (report.value("graph").isObject())
                report["graph"] = graphForFile(report.value("graph").toObject());
            writeFile(path, report);
        }
        catch (const std::exception& error)
        {
            workspaceState.showIssue(QString::fromUtf8(error.what()));
        }
    }
}

void WorkspaceFileDialogs::importGraph()
{
    const QString path{pathToOpen(workspaceWidget, "Import graph")};
    if (!path.isEmpty())
        workspaceState.files.importWorkflow(path);
}

void WorkspaceFileDialogs::exportGraph()
{
    WorkspaceFiles::Export choice{workspaceState.files.exportGraph()};
    if (choice.askName)
    {
        const QPointer<QWidget> owner{&workspaceWidget};
        bool ok{false};
        choice.name =
            QInputDialog::getText(owner, "Export graph JSON", "Workflow name", QLineEdit::Normal, choice.name, &ok)
                .trimmed();
        if (!owner || !ok || choice.name.isEmpty())
            return;
    }
    const QString path{pathToSave(workspaceWidget, "Export graph", choice.name + ".json")};
    if (!path.isEmpty())
        workspaceState.files.save(path, choice);
}

void WorkspaceFileDialogs::importComponent()
{
    const QPointer<QWidget> owner{&workspaceWidget};
    const QString path{pathToOpen(workspaceWidget, "Import component")};
    if (path.isEmpty())
        return;
    try
    {
        workspaceState.componentCommands.addComponent(readFile(path));
    }
    catch (const std::exception& error)
    {
        if (owner)
            workspaceState.refuse(QString::fromUtf8(error.what()));
    }
}

void WorkspaceFileDialogs::exportComponent(Object component)
{
    const QString path{
        pathToSave(workspaceWidget, "Export component", component.value("id").toString() + ".component.json")};
    if (!path.isEmpty())
    {
        try
        {
            writeFile(path, component);
        }
        catch (const std::exception& error)
        {
            workspaceState.showIssue(QString::fromUtf8(error.what()));
        }
    }
}
} // namespace smartflow
