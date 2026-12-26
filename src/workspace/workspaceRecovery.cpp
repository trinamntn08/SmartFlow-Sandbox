#include "workspaceRecovery.h"
#include "../flow/persistence/jsonFile.h"
#include "workspaceEditing.h"
#include <smartflow/project.h>
#include <smartflow/workspaceData.h>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QSaveFile>
#include <QUuid>
#include <exception>
#include <utility>

namespace smartflow
{
WorkspaceRecovery::WorkspaceRecovery(QString path) : path{std::move(path)} {}

bool WorkspaceRecovery::FileIdentity::matches(const FileIdentity& other) const
{
    if (exists != other.exists || revision != other.revision)
        return false;
    return !exists || !revision.isEmpty() || (!fingerprint.isEmpty() && fingerprint == other.fingerprint);
}

WorkspaceRecovery::ReadResult WorkspaceRecovery::readDisk(bool keepOriginal) const
{
    ReadResult result;
    result.identity.exists = QFile::exists(path);
    if (!result.identity.exists)
        return result;
    QByteArray bytes;
    try
    {
        bytes = detail::readJsonBytes(path);
    }
    catch (const std::exception& e)
    {
        result.issue = QString::fromUtf8(e.what());
        return result;
    }
    try
    {
        result.project = detail::parseJsonObject(bytes);
        result.identity.revision = result.project.take("autosaveRevision").toString();
    }
    catch (const std::exception& e)
    {
        result.issue = QString::fromUtf8(e.what());
    }
    // Malformed files and files saved elsewhere have no revision. Track the bytes we actually read at startup.
    if (result.identity.revision.isEmpty())
        result.identity.fingerprint = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
    if (keepOriginal)
        result.original = std::move(bytes);
    return result;
}

QString WorkspaceRecovery::restore(WorkspaceEditing& editing)
{
    if (path.isEmpty())
        return {};
    ReadResult saved{readDisk(true)};
    observed = std::move(saved.identity);
    if (!observed.exists)
        return {};
    if (saved.issue.isEmpty())
    {
        try
        {
            // Recovery can contain a standalone workspace instead of a project.
            editing.restore(std::move(saved.project));
            return {};
        }
        catch (const std::exception& e)
        {
            saved.issue = QString::fromUtf8(e.what());
        }
    }
    const QString warning{"Could not restore the last workspace. " + saved.issue};
    if (observed.revision.isEmpty() && observed.fingerprint.isEmpty())
        return warning;
    // Keep exactly what was read. The previous backup stays intact if writing its replacement fails.
    const QString kept{path + ".unreadable"};
    QSaveFile backup{kept};
    if (backup.open(QIODevice::WriteOnly) && backup.write(saved.original) == saved.original.size() && backup.commit())
        return warning + " A copy was kept as " + QFileInfo(kept).fileName() + ".";
    return warning;
}

void WorkspaceRecovery::enableWrites()
{
    writesEnabled = true;
}

QString WorkspaceRecovery::store(const Object& project)
{
    if (!writesEnabled || path.isEmpty())
        return {};
    try
    {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QLockFile lock{path + ".lock"};
        if (!lock.tryLock(100))
            return "Workspace is busy.";
        // Check the file under the lock so an older window cannot overwrite a newer one.
        const ReadResult disk{readDisk()};
        if (!observed.matches(disk.identity))
        {
            if (!disk.identity.exists)
                return "The recovery file was removed. Use Save project to keep this copy.";
            return !disk.issue.isEmpty()
                       ? "The recovery file can no longer be read. Use Save project to keep this copy."
                       : "Another window saved a newer project. Use Save project to keep this copy.";
        }
        Object out{projectForFile(project)};
        const QString nextRevision{QUuid::createUuid().toString()};
        out["autosaveRevision"] = nextRevision;
        writeFile(path, out);
        observed = {true, nextRevision, {}};
    }
    catch (const std::exception& e)
    {
        return QString::fromUtf8(e.what());
    }
    return {};
}
} // namespace smartflow
