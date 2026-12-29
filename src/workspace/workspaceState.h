#pragma once
#include "workspaceChanges.h"
#include "workspaceComponentCommands.h"
#include "workspaceEditing.h"
#include "workspaceExecution.h"
#include "workspaceFiles.h"
#include "workspaceHistory.h"
#include "workspaceLog.h"
#include "workspaceRecovery.h"
#include "workspaceWorkflowLibrary.h"
#include <smartflow/stepRegistry.h>
#include <QMap>
#include <QObject>
#include <QStringList>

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
    struct RestoreIssues
    {
        QString recovery;
        QString library;
    };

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

      private:
        friend class WorkspaceEditing;
        friend struct WorkspaceState;
        static Object activeGraphForProject(const Object& project);
        static Object workspaceForProject(const Object& project);
        QStringList notices;
        Object projectData;
    };

    ProjectState projectState;
    WorkspaceHistory history;

    WorkspaceRecovery recovery;
    WorkspaceWorkflowLibrary workflowLibrary;

    WorkspaceEditing editing;
    WorkspaceLog log;
    WorkspaceExecution execution;
    WorkspaceFiles files;
    WorkspaceComponentCommands componentCommands;

    explicit WorkspaceState(WorkspaceStartup startup);
    RestoreIssues restore();
    void viewsReady(const RestoreIssues& issues);
    Object activeGraph() const;
    QString selectedNode() const; // its ID in the active graph
    bool useMode() const;
    void storeRecovery();
    void reportValidation();
    void notifyRunState();
    void showIssue(QString);
    void showIssues(const QStringList& issues);
    bool refuse(QString message, QString* reason = nullptr);

  signals:
    void workspaceUpdated(WorkspaceChanges changes);
    void workspaceAboutToBeReplaced(); // discard drafts before replacing controls, even when IDs match
    void runStateChanged();
    void runProgressChanged();
    void schedulingChanged();
    void workflowExported();
    void issuesChanged(const QStringList& issues);
    void recoveryIssueChanged(const QString& message);

    void documentOpened(QString path, quint64 sequence);
    void workspaceChanged(QJsonObject workspace);
    void projectChanged(QJsonObject project);
    void useModeChanged(bool on);
    void selectionChanged(QString node);
    void progress(QJsonObject snapshot);
    void finished(QJsonObject snapshot);
    void lastRunInvalidated();
    void diagnostic(QString message);

  private:
    void showRecoveryIssue(const QString& issue);
};
} // namespace smartflow
