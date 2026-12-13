#pragma once
#include <smartflow/types.h>

namespace smartflow
{
struct WorkspaceState;

/// @brief Handles explicit document files and starts workspace recovery. The UI chooses paths.
class WorkspaceFiles
{
  public:
    struct RestoreIssues
    {
        QString recovery;
        QString library;
    };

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

    RestoreIssues restoreFiles();
    void showRecoveryIssue(const QString& issue);
    void store();
    void open(const QString& path, bool any); // an empty path does nothing
    Export exportChoice(bool workspace) const;
    void save(const QString& path, const Export& choice);
    void saveProject(const QString& path);

  private:
    WorkspaceState& workspaceState;
};
} // namespace smartflow
