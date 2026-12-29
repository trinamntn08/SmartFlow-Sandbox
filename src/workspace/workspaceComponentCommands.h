#pragma once
#include <smartflow/types.h>
#include <QStringList>

namespace smartflow
{
struct WorkspaceState;

/// @brief Modifies component definitions and instances.
class WorkspaceComponentCommands
{
  public:
    explicit WorkspaceComponentCommands(WorkspaceState& workspaceState);

    QList<Object> components() const;               // the valid library entries
    Object libraryUpdate(const Object& node) const; // the library's newest later version of an instance
    bool addComponent(Object component);
    bool removeComponent(QString id, qint64 version);
    QString createComponent(QStringList nodes, QString title, Object choice, QString* refusal = nullptr);
    QStringList insertComponent(const Object& component, bool asInstance);
    bool expandInstance(QString nodeId);
    bool updateInstance(QString nodeId);
    bool editCopy(const Object& component);

  private:
    WorkspaceState& workspaceState;
};
} // namespace smartflow
