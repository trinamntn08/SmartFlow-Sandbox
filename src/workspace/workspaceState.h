#pragma once
#include "workspaceComponentCommands.h"
#include "workspaceEditing.h"
#include "workspaceExecution.h"
#include "workspaceFiles.h"
#include "workspaceHistory.h"
#include "workspaceRecovery.h"
#include "workspaceView.h"
#include "workspaceWorkflowLibrary.h"
#include <smartflow/stepRegistry.h>
#include <QMap>
#include <QObject>
#include <memory>

namespace smartflow
{
struct WorkflowWorkspaceWidgetOptions;

/// @brief Holds project data, undo history, recovery files and runs, and coordinates edits, runs, and recovery.
/// The widgets are reached through view.
struct WorkspaceState final : QObject
{
    Q_OBJECT
  public:
    const Registry registry;
    QMap<QString, Object> presets;
    // The editor's widgets. The UI attaches them after constructing the state and before building them.
    std::unique_ptr<WorkspaceView> view;

    /// @brief Holds the current project and the active graph's workspace.
    class ProjectState
    {
      public:
        explicit ProjectState(Object workflowData);

        const Object& project() const
        {
            return document.project;
        }

        const Object& workspace() const
        {
            return document.workspace;
        }

        QString refusal;          // why the last refused change was refused
        bool announcedUse{false}; // the Use mode useModeChanged last reported

      private:
        friend class WorkspaceEditing;
        WorkspaceDocument document;
    };

    ProjectState projectState;
    WorkspaceHistory history;

    WorkspaceRecovery recovery;
    WorkspaceWorkflowLibrary workflowLibrary;

    WorkspaceEditing editing;
    WorkspaceExecution execution;
    WorkspaceFiles files;
    WorkspaceComponentCommands componentCommands;

    explicit WorkspaceState(WorkflowWorkspaceWidgetOptions startupOptions);
    ~WorkspaceState() override;
    Object graph() const;
    bool useMode() const;
    void showIssue(QString);
    bool refuse(QString);

  signals:
    void workspaceChanged(QJsonObject workspace);
    void projectChanged(QJsonObject project);
    void useModeChanged(bool on);
    void selectionChanged(QString node);
    void progress(QJsonObject snapshot);
    void finished(QJsonObject snapshot);
    void diagnostic(QString message);
};
} // namespace smartflow
