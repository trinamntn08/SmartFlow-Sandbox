#pragma once
#include "workspaceChanges.h"
#include "workspaceComponentCommands.h"
#include "workspaceEditing.h"
#include "workspaceExecution.h"
#include "workspaceFiles.h"
#include "workspaceHistory.h"
#include "workspaceRecovery.h"
#include "workspaceWorkflowLibrary.h"
#include <smartflow/stepRegistry.h>
#include <QMap>
#include <QObject>

namespace smartflow
{
/// @brief Initial document, registrations and run settings for a workspace widget session.
struct WorkspaceStartup
{
    Registry registry;
    QMap<QString, Object> presets;
    Object workflowData;
    Object context;
    QString autosaveFile;
    ExecutionOptions execution;
    bool liveUpdates{false};
};

/// @brief Holds project data, undo history, recovery files and runs, and coordinates edits, runs, and recovery.
struct WorkspaceState final : QObject
{
    Q_OBJECT
  public:
    const Registry registry;
    QMap<QString, Object> presets;

    /// @brief Holds the project and derives the active graph's workspace snapshot.
    class ProjectState
    {
      public:
        explicit ProjectState(Object workflowData);

        const Object& project() const
        {
            return projectData;
        }

        Object workspace() const;
        Object activeGraph() const;

        bool announcedUse{false}; // the Use mode useModeChanged last reported

      private:
        friend class WorkspaceEditing;
        static Object activeGraphForProject(const Object& project);
        static Object workspaceForProject(const Object& project);
        Object projectData;
    };

    ProjectState projectState;
    WorkspaceHistory history;

    WorkspaceRecovery recovery;
    WorkspaceWorkflowLibrary workflowLibrary;

    WorkspaceEditing editing;
    WorkspaceExecution execution;
    WorkspaceFiles files;
    WorkspaceComponentCommands componentCommands;

    explicit WorkspaceState(WorkspaceStartup startup);
    Object activeGraph() const;
    bool useMode() const;
    void showIssue(QString);
    bool refuse(QString message, QString* reason = nullptr);

  signals:
    void workspaceUpdated(WorkspaceChanges changes);
    void workspaceAboutToBeReplaced(); // discard drafts before replacing controls, even when IDs match
    void runStateChanged();
    void runProgressChanged();
    void schedulingChanged();
    void workflowExported();
    void issueChanged(const QString& message);
    void recoveryIssueChanged(const QString& message);

    void workspaceChanged(QJsonObject workspace);
    void projectChanged(QJsonObject project);
    void useModeChanged(bool on);
    void selectionChanged(QString node);
    void progress(QJsonObject snapshot);
    void finished(QJsonObject snapshot);
    void lastRunInvalidated();
    void diagnostic(QString message);
};
} // namespace smartflow
