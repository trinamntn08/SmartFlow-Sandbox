#pragma once

#include <smartflow/runner.h>
#include <smartflow/stepRegistry.h>

#include <QtCore/QMap>
#include <QtCore/QString>
#include <QtWidgets/QWidget>
#include <memory>

namespace smartflow
{
/// @brief Lets the host configure workspace operations, initial workflow data, and an optional Viewer.
struct WorkflowWorkspaceWidgetOptions
{
    Registry registry;
    QMap<QString, Object> presets;
    Object initialWorkflowData;
    Object context;
    QString autosaveFile;
    QString viewerTitle{"Viewer"};
    QWidget* viewer{nullptr};
    ExecutionOptions execution;
    bool liveUpdates{false}; // run again after each graph or context change
};

/// @brief This class orchestrates workflow editing, execution, and result display.
class WorkflowWorkspaceWidget final : public QWidget
{
    Q_OBJECT
  public:
    explicit WorkflowWorkspaceWidget(WorkflowWorkspaceWidgetOptions options, QWidget* parent = nullptr);
    ~WorkflowWorkspaceWidget() override;
    Object activeGraph() const;
    Object workspace() const;
    Object project() const;
    Object lastRun() const;
    // A graph or workspace replaces the active graph as one undoable edit. A project replaces every graph.
    bool loadDocument(Object workflowData);
    bool setActiveGraph(QString graphId);
    // Selects a unique node in the active graph without an undo step. Returns false for an invalid ID
    // or when switching steps would discard a focused inspector draft.
    bool selectNode(QString id);
    // Graphs and the component library of the project. Each returns false and reports a diagnostic when
    // the change is refused. Library and graph-list changes are not part of a graph's undo history.
    bool addGraph(Object graph);       // becomes the active graph
    bool removeGraph(QString graphId); // a project keeps at least one graph
    bool addComponent(Object component);
    bool removeComponent(QString id, int version);
    bool removeComponentVersion(QString id, qint64 version);
    // Replaces nodes of the active graph by one instance of a new component, as one undoable edit, and
    // adds the component to the library. choice holds the componentCandidates rows to expose.
    // Returns the instance's node ID, or an empty string when refused.
    QString createComponent(QStringList nodes, QString title, Object choice);
    // Adds a component to the active graph as one instance, or as a plain copy of its steps, as one
    // undoable edit. Returns the new node IDs.
    QStringList insertComponent(Object component, bool asInstance = true);
    bool expandInstance(QString nodeId); // one undoable edit
    // Use mode shows one instance of the active graph as a tool: its exposed controls, a chosen output
    // and the run's progress. The choice is saved with the graph's view under "use".
    bool useMode() const;
    void setUseMode(bool on);
    void setInputContext(Object context);
    ExecutionOptions executionOptions() const;
    void setExecutionOptions(ExecutionOptions options); // a change cancels the current run
    bool liveUpdates() const;
    void setLiveUpdates(bool on);
    // Execution and history commands can also be connected to Qt signals.
  public slots:
    void start();
    void cancel();
    void undo();
    void redo();
    // WorkflowWorkspaceWidget notifications are delivered on the UI thread.
  signals:
    void workspaceChanged(QJsonObject workspace);
    void projectChanged(QJsonObject project);
    void useModeChanged(bool on);
    void selectionChanged(QString node);
    void progress(QJsonObject snapshot);
    void finished(QJsonObject snapshot);
    // A displayed report was cleared by an edit, context change, or new run. Query lastRun() for current state.
    void lastRunInvalidated();
    void diagnostic(QString message);
    // File > Open accepted a document. The retained state is available before workspaceChanged.
    // If a receiver can open another file, track the path with the greatest sequence for this widget.
    void documentOpened(QString path, quint64 sequence);

  private:
    struct Private;
    std::unique_ptr<Private> impl;
};
} // namespace smartflow
