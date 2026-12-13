#pragma once
#include <QFlags>
#include <QString>

namespace smartflow
{
/// @brief Lets editing, execution and file commands update the editor's widgets without depending on them.
class WorkspaceView
{
  public:
    enum Change
    {
        Document = 1 << 0,
        Selection = 1 << 1,
        Canvas = 1 << 2,
        Panels = 1 << 3,
        ComponentLibrary = 1 << 4,
        UseView = 1 << 5
    };
    Q_DECLARE_FLAGS(Changes, Change)

    virtual ~WorkspaceView() = default;

    virtual void refresh(Changes changes) = 0; // also updates history and the validation banner
    virtual void refreshRunState() = 0;        // starts, finishes, cancellation, and invalidation
    virtual void refreshProgress() = 0;        // reports and previews during a run
    virtual void refreshMenus() = 0;           // the graph and workflow menus follow the project and the library
    virtual void syncScheduling() = 0;         // the run settings follow the execution options
    virtual void showIssue(const QString& message) = 0;
    virtual void showRecoveryIssue(const QString& message) = 0; // stays until a successful recovery write
    // A replaced document can have the same step and tool IDs. What was typed into the controls of
    // the previous one is dropped and the next refresh builds them again.
    virtual void discardDrafts() = 0;
    // Called before the state goes away: widget callbacks stop reaching it.
    virtual void detach() = 0;
};
Q_DECLARE_OPERATORS_FOR_FLAGS(WorkspaceView::Changes)
} // namespace smartflow
