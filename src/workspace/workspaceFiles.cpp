#include "workspaceFiles.h"
#include "workspaceState.h"
#include <smartflow/workspaceData.h>
#include <smartflow/graphData.h>
#include <smartflow/validation.h>
#include <smartflow/project.h>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QUuid>
#include <stdexcept>

namespace smartflow
{
WorkspaceFiles::WorkspaceFiles(WorkspaceState& workspaceState) : workspaceState(workspaceState) {}

QString WorkspaceFiles::restoreFiles()
{
    QString initialIssue;
    if (!workspaceState.fileState.autosaveFile.isEmpty() && QFile::exists(workspaceState.fileState.autosaveFile))
    {
        try
        {
            // Recovery data is a project. A version-1 workspace written by an earlier build is migrated.
            Object data{readFile(workspaceState.fileState.autosaveFile)};
            workspaceState.fileState.autosaveRevision = data["autosaveRevision"].toString();
            data.remove("autosaveRevision");
            Object restored{readProject(data, false)};
            Object view{workspaceOf(restored)};
            workspaceState.projectState.project = restored;
            workspaceState.projectState.activeWorkspace = view;
        }
        catch (const std::exception& e)
        {
            // The next edit replaces the recovery file, so keep what could not be read beside it.
            QString kept{workspaceState.fileState.autosaveFile + ".unreadable"};
            QFile::remove(kept);
            initialIssue = "Could not restore the last workspace. " + QString::fromUtf8(e.what()) +
                           (QFile::copy(workspaceState.fileState.autosaveFile, kept)
                                ? " A copy was kept as " + QFileInfo(kept).fileName() + "."
                                : QString());
        }
    }
    if (QFile::exists(libraryPath()))
        try
        {
            Object saved{readFile(libraryPath())};
            for (const QString& key : saved.keys())
                if (structureIssue(saved[key].toObject()).isEmpty())
                    workspaceState.fileState.library[key] = saved[key].toObject();
        }
        catch (const std::exception& e)
        {
            initialIssue = e.what();
        }
    return initialIssue;
}

QString WorkspaceFiles::libraryPath() const
{
    return workspaceState.fileState.autosaveFile.isEmpty() ? QString{}
                                                           : workspaceState.fileState.autosaveFile + ".workflows.json";
}

void WorkspaceFiles::store()
{
    if (workspaceState.fileState.constructing || workspaceState.fileState.autosaveFile.isEmpty())
        return;
    QString path{workspaceState.fileState.autosaveFile};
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
        if (disk["autosaveRevision"].toString() != workspaceState.fileState.autosaveRevision)
        {
            workspaceState.showIssue(
                unreadable ? "The recovery file can no longer be read. Use Save project to keep this copy."
                           : "Another window saved a newer project. Use Save project to keep this copy.");
            return;
        }
        Object out{workspaceState.projectState.project};
        auto revision{QUuid::createUuid().toString()};
        out["autosaveRevision"] = revision;
        writeFile(path, out);
        workspaceState.fileState.autosaveRevision = revision;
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
    workspaceState.fileState.library[name] = graph;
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
void WorkspaceFiles::open(const QString& path, bool any)
{
    if (path.isEmpty())
        return;
    try
    {
        Object data{readFile(path)};
        if (any)
        {
            workspaceState.editing.load(data);
            return;
        }
        Object next{workspaceFor(data)};
        for (const char* key : {"panels", "row", "column"})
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
        workspaceState.view->discardInspectorDrafts();
        if (next != workspaceState.projectState.activeWorkspace)
            workspaceState.editing.apply(next, true);
        else
            workspaceState.view->refresh();
        if (!libraryIssue.isEmpty())
            workspaceState.showIssue(libraryIssue);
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
    const QString savedName{workspaceState.fileState.library.key(choice.graph)};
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
        writeFile(path, choice.workspace ? workspaceState.projectState.activeWorkspace : choice.graph);
        if (!choice.workspace && !choice.preset)
            remember(choice.name, choice.graph);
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
        writeFile(path, workspaceState.projectState.project);
    }
    catch (const std::exception& e)
    {
        workspaceState.showIssue(QString::fromUtf8(e.what()));
    }
}
} // namespace smartflow
