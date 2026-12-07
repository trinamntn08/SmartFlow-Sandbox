#pragma once
#include <QString>

namespace smartflow
{
/// @brief Lets editing, execution and file commands update the editor's widgets without depending on them.
class WorkspaceView
{
  public:
    virtual ~WorkspaceView() = default;

    virtual void refresh() = 0;        // every panel follows the project, the history and the run
    virtual void refreshRun() = 0;     // the run's displays follow a new progress snapshot
    virtual void refreshMenus() = 0;   // the graph and workflow menus follow the project and the library
    virtual void syncScheduling() = 0; // the run settings follow the execution options
    virtual void showIssue(const QString& message) = 0; // an empty message hides the banner
    // A replaced document can have the same step and tool IDs. What was typed into the controls of
    // the previous one is dropped and the next refresh builds them again.
    virtual void discardInspectorDrafts() = 0;
    virtual void discardUseDrafts() = 0;
    // Called before the state goes away: widget callbacks stop reaching it.
    virtual void detach() = 0;
};
} // namespace smartflow
