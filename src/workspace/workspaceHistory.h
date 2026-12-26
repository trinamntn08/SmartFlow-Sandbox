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
    enum class Scope
    {
        GraphEdit,
        WorkspaceLoad
    };

    bool canUndo() const;
    bool canRedo() const;
    void record(const Object& previous, const Object& next, Scope scope);
    Object destination(const Object& workspace, Direction direction) const;
    void advance(const Object& previous, const Object& next, Direction direction);
    void switchGraph(const QString& previous, const QString& next);
    void removeGraph(const QString& removed, const QString& current, const QString& next);
    void clear();

  private:
    struct Entry
    {
        Scope scope{Scope::GraphEdit};
        Object fields;
        Object expectedLayout;

        bool applies(const Object& workspace, const QString& key) const;
    };

    struct Entries
    {
        QList<Entry> undo;
        QList<Entry> redo;
    };

    Entries active;
    QMap<QString, Entries> inactive;
};
} // namespace smartflow
