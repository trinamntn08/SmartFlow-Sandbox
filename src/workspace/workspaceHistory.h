#pragma once
#include <smartflow/types.h>
#include <QList>
#include <QMap>

namespace smartflow
{
/// @brief Stores each graph's undo and redo entries across graph switches and renames.
class WorkspaceHistory
{
  public:
    enum class Direction
    {
        Undo,
        Redo
    };

    bool canUndo() const;
    bool canRedo() const;
    void record(const Object& workspace);
    Object destination(const Object& workspace, Direction direction) const;
    void advance(const Object& workspace, Direction direction);
    void switchGraph(const QString& previous, const QString& next);
    void removeGraph(const QString& removed, const QString& current, const QString& next);
    void clear();

  private:
    struct Entries
    {
        QList<Object> undo;
        QList<Object> redo;
    };

    Entries active;
    QMap<QString, Entries> inactive;
};
} // namespace smartflow
