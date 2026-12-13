#pragma once
#include <smartflow/workflowWorkspaceWidget.h>
#include "workspaceComponentCommands.h"
#include "workspaceEditing.h"
#include "workspaceExecution.h"
#include "workspaceFiles.h"
#include "workspaceHistory.h"
#include "workspaceRecovery.h"
#include "workspaceView.h"
#include "workspaceWorkflowLibrary.h"
#include <memory>

QT_BEGIN_NAMESPACE
template <typename T> class QFutureWatcher;
class QTimer;
QT_END_NAMESPACE

namespace smartflow
{
/// @brief Holds project data, undo history, recovery files and runs, and coordinates edits, runs, and recovery.
/// The widgets are reached through view.
struct WorkspaceState
{
    WorkflowWorkspaceWidget* ui;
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

    /// @brief Holds the current run settings, report, and background jobs.
    struct RunState
    {
        Object context;
        ExecutionOptions execution;
        bool liveUpdates{false};
        Object report{};

        struct Caches
        {
            ExecutionPlanCache plans;
            Cache results;
        };

        Caches caches;

        struct Job
        {
            std::shared_ptr<std::atomic_bool> stop;
            QFutureWatcher<Object>* watcher;
        };

        QList<Job> jobs{};
        quint64 generation{0};
        bool running{false};
        bool cancelling{false};
        // The timer debounces live updates. Pending requests wait for the previous job to finish.
        QTimer* liveTimer{nullptr};
        bool livePending{false};
        bool manualPending{false};
    };

    RunState runState;

    WorkspaceEditing editing;
    WorkspaceExecution execution;
    WorkspaceFiles files;
    WorkspaceComponentCommands componentCommands;

    WorkspaceState(WorkflowWorkspaceWidget* workspace, WorkflowWorkspaceWidgetOptions startupOptions);
    ~WorkspaceState();
    void showIssue(QString);
    bool refuse(QString);
};
} // namespace smartflow
