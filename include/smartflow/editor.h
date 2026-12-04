#pragma once
#include "execution.h"
#include "registry.h"
#include <QtCore/QMap>
#include <QtCore/QString>
#include <QtWidgets/QWidget>
#include <memory>

namespace smartflow
{
struct EditorOptions
{
    // The host supplies available operations, initial data, and optional output widgets.
    Registry registry;
    QMap<QString, Object> presets;
    Object initialDocument;
    Object context;
    QString autosaveFile;
    QString viewerTitle{"Viewer"};
    QWidget* viewer{nullptr};
    QWidget* results{nullptr};
    ExecutionOptions execution;
    bool liveUpdates{false}; // run again after each graph or context change
};

class Editor final : public QWidget
{
    Q_OBJECT
  public:
    explicit Editor(EditorOptions options, QWidget* parent = nullptr);
    ~Editor() override;
    Object graph() const;
    Object workspace() const;
    Object project() const;
    Object lastRun() const;
    // A graph or workspace replaces the active graph as one undoable edit. A project replaces every graph.
    bool loadDocument(Object document);
    bool setActiveGraph(QString graphId);
    // Graphs and the component library of the project. Each returns false and reports a diagnostic when
    // the change is refused. Library and graph-list changes are not part of a graph's undo history.
    bool addGraph(Object graph);       // becomes the active graph
    bool removeGraph(QString graphId); // a project keeps at least one graph
    bool addComponent(Object component);
    bool removeComponent(QString id, int version);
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
    // Editor notifications are delivered on the UI thread.
  signals:
    void documentChanged(QJsonObject workspace);
    void projectChanged(QJsonObject project);
    void useModeChanged(bool on);
    void selectionChanged(QString node);
    void progress(QJsonObject snapshot);
    void finished(QJsonObject snapshot);
    void diagnostic(QString message);

  private:
    struct State;
    std::unique_ptr<State> d;
};
} // namespace smartflow
