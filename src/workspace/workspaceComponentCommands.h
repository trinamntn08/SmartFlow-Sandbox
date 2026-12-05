#pragma once
#include <smartflow/types.h>
#include <QPointF>
#include <QStringList>
#include <functional>

namespace smartflow
{
struct WorkspaceState;

// A free place for count cards in a row: the wanted point, moved down until nothing is in the way.
QPointF freeSpot(const Object& positions, QPointF wanted, int count = 1);
// An ID made from a title: lowercase, with a dash for every character an ID cannot hold.
QString slug(QString text, QString fallback);
QString unusedId(QString base, const std::function<bool(const QString&)>& used);

/// @brief Modifies component definitions and instances.
class WorkspaceComponentCommands
{
  public:
    explicit WorkspaceComponentCommands(WorkspaceState& workspaceState);

    QList<Object> components() const;               // the valid library entries
    Object libraryUpdate(const Object& node) const; // the library's other definition of an instance
    bool addComponent(Object component);
    bool removeComponent(QString id, int version);
    QString createComponent(QStringList nodes, QString title, Object choice);
    QStringList insertComponent(Object component, bool asInstance);
    bool expandInstance(QString nodeId);
    bool updateInstance(QString nodeId);
    bool editCopy(Object component);

  private:
    WorkspaceState& workspaceState;
};
} // namespace smartflow
