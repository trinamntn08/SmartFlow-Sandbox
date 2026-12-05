#include "workspaceFiles.h"
#include "workspaceState.h"
#include <smartflow/workflowData.h>
#include <smartflow/graph.h>
#include <smartflow/workflowProject.h>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QLockFile>
#include <QUuid>
#include <stdexcept>

namespace smartflow
{
WorkspaceFiles::WorkspaceFiles(WorkspaceState& workspaceState) : workspaceState(workspaceState) {}

QString WorkspaceFiles::restoreFiles()
{
    QString initialIssue;
    if (!workspaceState.autosaveFile.isEmpty() && QFile::exists(workspaceState.autosaveFile))
    {
        try
        {
            // Recovery data is a project. A version-1 workspace written by an earlier build is migrated.
            auto data{readFile(workspaceState.autosaveFile)};
            workspaceState.autosaveRevision = data["autosaveRevision"].toString();
            data.remove("autosaveRevision");
            auto restored{readProject(data, false)};
            auto view{workspaceOf(restored)};
            workspaceState.projectState.project = restored;
            workspaceState.projectState.activeWorkspace = view;
        }
        catch (const std::exception& e)
        {
            // The next edit replaces the recovery file, so keep what could not be read beside it.
            auto kept{workspaceState.autosaveFile + ".unreadable"};
            QFile::remove(kept);
            initialIssue = "Could not restore the last workspace. " + QString::fromUtf8(e.what()) +
                           (QFile::copy(workspaceState.autosaveFile, kept)
                                ? " A copy was kept as " + QFileInfo(kept).fileName() + "."
                                : QString());
        }
    }
    if (QFile::exists(libraryPath()))
        try
        {
            auto saved{readFile(libraryPath())};
            for (auto key : saved.keys())
                if (structureIssue(saved[key].toObject()).isEmpty())
                    workspaceState.library[key] = saved[key].toObject();
        }
        catch (const std::exception& e)
        {
            initialIssue = e.what();
        }
    return initialIssue;
}

QString WorkspaceFiles::libraryPath() const
{
    return workspaceState.autosaveFile.isEmpty() ? QString{} : workspaceState.autosaveFile + ".workflows.json";
}

void WorkspaceFiles::store()
{
    if (workspaceState.constructing || workspaceState.autosaveFile.isEmpty())
        return;
    auto path{workspaceState.autosaveFile};
    try
    {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QLockFile lock{path + ".lock"};
        if (!lock.tryLock(100))
            throw std::runtime_error("Workspace is busy.");
        // Check the saved revision under the lock so an older window cannot overwrite a newer one.
        Object disk;
        bool unreadable{false};
        if (QFile::exists(path))
        {
            try
            {
                disk = readFile(path);
            }
            catch (const std::exception&)
            {
                unreadable = true;
            }
        }
        if (disk["autosaveRevision"].toString() != workspaceState.autosaveRevision)
        {
            workspaceState.showIssue(
                unreadable ? "The recovery file can no longer be read. Use Save project to keep this copy."
                           : "Another window saved a newer project. Use Save project to keep this copy.");
            return;
        }
        auto out{workspaceState.projectState.project};
        auto revision{QUuid::createUuid().toString()};
        out["autosaveRevision"] = revision;
        writeFile(path, out);
        workspaceState.autosaveRevision = revision;
    }
    catch (const std::exception& e)
    {
        workspaceState.showIssue(QString::fromUtf8(e.what()));
    }
}

void WorkspaceFiles::remember(QString name, Object graph)
{
    if (name.trimmed().isEmpty())
        return;
    workspaceState.library[name] = graph;
    if (libraryPath().isEmpty())
        return;
    // Named workflows use a separate locked profile file from project recovery.
    QDir().mkpath(QFileInfo(libraryPath()).absolutePath());
    QLockFile lock{libraryPath() + ".lock"};
    if (!lock.tryLock(200))
        throw std::runtime_error("Workflow library is busy.");
    Object obj;
    if (QFile::exists(libraryPath()))
        obj = readFile(libraryPath());
    obj[name] = graph;
    writeFile(libraryPath(), obj);
}

// Open accepts a project, workspace or graph. Import accepts a graph and names it in the workflow library.
void WorkspaceFiles::open(bool any)
{
    auto path{QFileDialog::getOpenFileName(workspaceState.ui, any ? "Open project, workspace or graph" : "Import graph",
                                           {}, "JSON (*.json)")};
    if (path.isEmpty())
        return;
    try
    {
        auto data{readFile(path)};
        if (any)
        {
            workspaceState.editing.load(data);
            return;
        }
        auto next{workspaceFor(data)};
        for (auto key : {"panels", "row", "column"})
            next[key] = workspaceState.projectState.activeWorkspace[key];
        withWorkspace(workspaceState.projectState.project,
                      next); // throws before anything changes when another graph has this ID
        QString libraryIssue;
        try
        {
            remember(QFileInfo(path).completeBaseName(), next["graph"].toObject());
        }
        catch (const std::exception& e)
        {
            libraryIssue =
                QString("Workflow opened. Could not update its library entry: ") + QString::fromUtf8(e.what());
        }
        workspaceState.execution.invalidate();
        workspaceState.widgets.inspectorGraph = {};
        workspaceState.editing.apply(next, true);
        workspaceState.layout.refresh();
        if (!libraryIssue.isEmpty())
            workspaceState.showIssue(libraryIssue);
    }
    catch (const std::exception& e)
    {
        workspaceState.showIssue(QString::fromUtf8(e.what()));
    }
}

void WorkspaceFiles::save(bool workspace)
{
    auto graph{workspaceState.ui->graph()};
    QString name{graph["id"].toString()};
    const auto presetName{workspaceState.presets.key(graph)};
    const auto savedName{workspaceState.library.key(graph)};
    if (!workspace && !savedName.isEmpty())
        name = savedName;
    if (!workspace && presetName.isEmpty() && savedName.isEmpty())
    {
        bool ok{false};
        name =
            QInputDialog::getText(workspaceState.ui, "Export graph JSON", "Workflow name", QLineEdit::Normal, name, &ok)
                .trimmed();
        if (!ok || name.isEmpty())
            return;
    }
    auto path{QFileDialog::getSaveFileName(workspaceState.ui, workspace ? "Export workspace" : "Export graph",
                                           name + (workspace ? ".workspace.json" : ".json"), "JSON (*.json)")};
    if (path.isEmpty())
        return;
    try
    {
        writeFile(path, workspace ? workspaceState.projectState.activeWorkspace : graph);
        if (!workspace && presetName.isEmpty())
            remember(name, graph);
        workspaceState.layout.refreshMenus();
    }
    catch (const std::exception& e)
    {
        workspaceState.showIssue(QString::fromUtf8(e.what()));
    }
}

void WorkspaceFiles::saveProject()
{
    auto path{QFileDialog::getSaveFileName(workspaceState.ui, "Save project",
                                           workspaceState.projectState.project["id"].toString() + ".project.json",
                                           "JSON (*.json)")};
    if (path.isEmpty())
        return;
    try
    {
        writeFile(path, workspaceState.projectState.project);
    }
    catch (const std::exception& e)
    {
        workspaceState.showIssue(QString::fromUtf8(e.what()));
    }
}
} // namespace smartflow
