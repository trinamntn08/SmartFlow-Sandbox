#pragma once
#include <smartflow/types.h>
#include <QByteArray>
#include <QString>

namespace smartflow
{
class WorkspaceEditing;

/// @brief Restores and atomically saves the workspace widget's recovery file.
class WorkspaceRecovery
{
  public:
    explicit WorkspaceRecovery(QString path);

    QString restore(WorkspaceEditing& editing);
    void enableWrites();
    QString store(const Object& project);

  private:
    struct FileIdentity
    {
        bool exists{false};
        QString revision;
        QByteArray fingerprint;

        bool matches(const FileIdentity& other) const;
    };

    struct ReadResult
    {
        FileIdentity identity;
        Object project;
        QString issue;
        QByteArray original;
    };

    ReadResult readDisk(bool keepOriginal = false) const;
    const QString path;
    FileIdentity observed;
    bool writesEnabled{false};
};
} // namespace smartflow
