#pragma once
#include <smartflow/workflowWorkspaceWidget.h>
#include "workspaceComponentCommands.h"
#include "workspaceEditing.h"
#include "workspaceExecution.h"
#include "workspaceFiles.h"
#include "workspaceView.h"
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

    /// @brief Holds the project, the active graph's workspace, and undo/redo history for each graph.
    struct ProjectState
    {
        explicit ProjectState(Object workflowData);

        Object project;
        // The active graph's workspace view. Accepted edits keep this in sync with the project.
        Object activeWorkspace;

        struct History
        {
            QList<Object> undoEntries;
            QList<Object> redoEntries;
        };

        History activeHistory;
        QMap<QString, History> inactiveHistories; // keyed by graph ID
        QString refusal;                          // why the last refused change was refused
        bool announcedUse{false};                 // the Use mode useModeChanged last reported
    };

    ProjectState projectState;

    /// @brief Holds the recovery file, the revision this window last wrote to it, and the named workflows.
    struct FileState
    {
        QString autosaveFile;
        QString autosaveRevision;
        QMap<QString, Object> library; // named workflows, saved beside the recovery file
        bool constructing{true};       // nothing is written until the restored project is shown
    };

    FileState fileState;

    /// @brief Holds the current run settings, report, and background jobs.
    struct RunState
    {
        Object context;
        ExecutionOptions execution;
        bool liveUpdates{false};
        Object report{};
        Cache cache{};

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
