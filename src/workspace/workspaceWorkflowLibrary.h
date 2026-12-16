#pragma once
#include <smartflow/types.h>
#include <QMap>
#include <QString>

namespace smartflow
{
/// @brief Holds named workflows and, if configured, saves them beside the recovery file.
class WorkspaceWorkflowLibrary
{
  public:
    explicit WorkspaceWorkflowLibrary(const QString& recoveryPath);

    QString restore();
    bool remember(const QString& name, const Object& graph); // true if the session's entries changed

    const QMap<QString, Object>& entries() const
    {
        return workflows;
    }

  private:
    const QString path;
    QMap<QString, Object> workflows;
};
} // namespace smartflow
