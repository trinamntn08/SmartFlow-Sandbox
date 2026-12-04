#include "editorFiles.h"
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
QString Editor::State::restoreFiles()
{
    QString initialIssue;
    if (!options.autosaveFile.isEmpty() && QFile::exists(options.autosaveFile))
    {
        try
        {
            // Recovery data is a project. A version-1 workspace written by an earlier build is migrated.
            auto data = readFile(options.autosaveFile);
            autosaveRevision = data["autosaveRevision"].toString();
            data.remove("autosaveRevision");
            auto restored = readProject(data, false);
            auto view = workspaceOf(restored);
            project = restored;
            doc = view;
        }
        catch (const std::exception& e)
        {
            // The next edit replaces the recovery file, so keep what could not be read beside it.
            auto kept = options.autosaveFile + ".unreadable";
            QFile::remove(kept);
            initialIssue =
                "Could not restore the last workspace. " + QString::fromUtf8(e.what()) +
                (QFile::copy(options.autosaveFile, kept) ? " A copy was kept as " + QFileInfo(kept).fileName() + "."
                                                         : QString());
        }
    }
    if (QFile::exists(libraryPath()))
        try
        {
            auto saved = readFile(libraryPath());
            for (auto k : saved.keys())
                if (structureIssue(saved[k].toObject()).isEmpty())
                    library[k] = saved[k].toObject();
        }
        catch (const std::exception& e)
        {
            initialIssue = e.what();
        }
    return initialIssue;
}

QString Editor::State::libraryPath() const
{
    return options.autosaveFile.isEmpty() ? QString{} : options.autosaveFile + ".workflows.json";
}

void Editor::State::store()
{
    if (constructing || options.autosaveFile.isEmpty())
        return;
    auto path = options.autosaveFile;
    try
    {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QLockFile lock(path + ".lock");
        if (!lock.tryLock(100))
            throw std::runtime_error("Workspace is busy.");
        Object disk;
        bool unreadable = false;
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
        if (disk["autosaveRevision"].toString() != autosaveRevision)
        {
            showIssue(unreadable ? "The recovery file can no longer be read. Use Save project to keep this copy."
                                 : "Another window saved a newer project. Use Save project to keep this copy.");
            return;
        }
        auto out = project;
        auto revision = QUuid::createUuid().toString();
        out["autosaveRevision"] = revision;
        writeFile(path, out);
        autosaveRevision = revision;
    }
    catch (const std::exception& e)
    {
        showIssue(QString::fromUtf8(e.what()));
    }
}

void Editor::State::remember(QString name, Object graph)
{
    if (name.trimmed().isEmpty())
        return;
    library[name] = graph;
    if (libraryPath().isEmpty())
        return;
    QDir().mkpath(QFileInfo(libraryPath()).absolutePath());
    QLockFile lock(libraryPath() + ".lock");
    if (!lock.tryLock(200))
        throw std::runtime_error("Workflow library is busy.");
    Object obj;
    if (QFile::exists(libraryPath()))
        obj = readFile(libraryPath());
    obj[name] = graph;
    writeFile(libraryPath(), obj);
}

// Open accepts a project, workspace or graph. Import accepts a graph and names it in the workflow library.
void Editor::State::open(bool any)
{
    auto path = QFileDialog::getOpenFileName(ui, any ? "Open project, workspace or graph" : "Import graph", {},
                                             "JSON (*.json)");
    if (path.isEmpty())
        return;
    try
    {
        auto data = readFile(path);
        if (any)
        {
            load(data);
            return;
        }
        auto next = workspaceFor(data);
        for (auto key : {"panels", "row", "column"})
            next[key] = doc[key];
        withWorkspace(project, next); // throws before anything changes when another graph has this ID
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
        invalidate();
        inspectorGraph = {};
        apply(next, true);
        refresh();
        if (!libraryIssue.isEmpty())
            showIssue(libraryIssue);
    }
    catch (const std::exception& e)
    {
        showIssue(QString::fromUtf8(e.what()));
    }
}

void Editor::State::save(bool workspace)
{
    auto g = ui->graph();
    QString name = g["id"].toString();
    const auto presetName = options.presets.key(g);
    const auto savedName = library.key(g);
    if (!workspace && !savedName.isEmpty())
        name = savedName;
    if (!workspace && presetName.isEmpty() && savedName.isEmpty())
    {
        bool ok = false;
        name = QInputDialog::getText(ui, "Export graph JSON", "Workflow name", QLineEdit::Normal, name, &ok).trimmed();
        if (!ok || name.isEmpty())
            return;
    }
    auto path = QFileDialog::getSaveFileName(ui, workspace ? "Export workspace" : "Export graph",
                                             name + (workspace ? ".workspace.json" : ".json"), "JSON (*.json)");
    if (path.isEmpty())
        return;
    try
    {
        writeFile(path, workspace ? doc : g);
        if (!workspace && presetName.isEmpty())
            remember(name, g);
        refreshMenus();
    }
    catch (const std::exception& e)
    {
        showIssue(QString::fromUtf8(e.what()));
    }
}

void Editor::State::saveProject()
{
    auto path =
        QFileDialog::getSaveFileName(ui, "Save project", project["id"].toString() + ".project.json", "JSON (*.json)");
    if (path.isEmpty())
        return;
    try
    {
        writeFile(path, project);
    }
    catch (const std::exception& e)
    {
        showIssue(QString::fromUtf8(e.what()));
    }
}
} // namespace smartflow
