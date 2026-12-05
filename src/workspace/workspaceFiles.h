#pragma once
#include <smartflow/types.h>

namespace smartflow
{
struct WorkspaceState;

/// @brief Opens, saves, and restores projects and workflow files.
class WorkspaceFiles
{
  public:
    explicit WorkspaceFiles(WorkspaceState& workspaceState);

    QString restoreFiles();
    void store();
    void remember(QString, Object);
    void open(bool any);
    void save(bool workspace);
    void saveProject();

  private:
    QString libraryPath() const;

    WorkspaceState& workspaceState;
};
} // namespace smartflow
