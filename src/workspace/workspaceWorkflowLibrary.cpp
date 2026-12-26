#include "workspaceWorkflowLibrary.h"
#include <smartflow/componentStorage.h>
#include <smartflow/workspaceData.h>
#include <smartflow/graphData.h>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <stdexcept>

namespace smartflow
{
WorkspaceWorkflowLibrary::WorkspaceWorkflowLibrary(const QString& recoveryPath)
    : path{recoveryPath.isEmpty() ? QString{} : recoveryPath + ".workflows.json"}
{
}

QString WorkspaceWorkflowLibrary::restore()
{
    if (path.isEmpty() || !QFile::exists(path))
        return {};
    try
    {
        const Object saved{readFile(path)};
        for (const QString& name : saved.keys())
        {
            const auto graph{saved.value(name).toObject()};
            if (structureIssue(graph).isEmpty())
                workflows[name] = graphFromFile(graph);
        }
    }
    catch (const std::exception& e)
    {
        return QString::fromUtf8(e.what());
    }
    return {};
}

bool WorkspaceWorkflowLibrary::remember(const QString& name, const Object& graph)
{
    if (name.trimmed().isEmpty())
        return false;
    if (!path.isEmpty())
    {
        if (!QDir().mkpath(QFileInfo(path).absolutePath()))
            throw std::runtime_error("Could not create the workflow library directory.");
        QLockFile lock{path + ".lock"};
        if (!lock.tryLock(200))
            throw std::runtime_error("Workflow library is busy.");
        // Merge against the latest file while locked so another window's entries survive.
        Object saved;
        if (QFile::exists(path))
            saved = readFile(path);
        saved[name] = graph;
        for (auto entry{saved.begin()}; entry != saved.end(); ++entry)
        {
            const auto stored{entry.value().toObject()};
            if (structureIssue(stored).isEmpty())
                entry.value() = graphForFile(stored);
        }
        writeFile(path, saved);
    }
    const auto existing{workflows.constFind(name)};
    if (existing != workflows.constEnd() && existing.value() == graph)
        return false;
    workflows.insert(name, graph);
    return true;
}
} // namespace smartflow
