#pragma once
#include <smartflow/types.h>

namespace smartflow
{
struct WorkspaceState;

/// @brief Opens, saves, and restores projects and workflow files. The UI chooses the paths.
class WorkspaceFiles
{
  public:
    /// @brief A graph or workspace export, captured when it is chosen. The UI may ask for another name.
    struct Export
    {
        bool workspace{false};
        Object graph;
        QString name;        // the file's suggested name, and the workflow's name in the library
        bool preset{false};  // a preset graph is not added to the library
        bool askName{false}; // a graph that is neither a preset nor in the library needs a name
    };

    explicit WorkspaceFiles(WorkspaceState& workspaceState);

    QString restoreFiles();
    void store();
    void remember(QString, Object);
    void open(const QString& path, bool any); // an empty path does nothing
    Export exportChoice(bool workspace) const;
    void save(const QString& path, const Export& choice);
    void saveProject(const QString& path);

  private:
    QString libraryPath() const;

    WorkspaceState& workspaceState;
};
} // namespace smartflow
