#pragma once
#include <smartflow/Editor.h>
#include "canvas.h"
#include <QtWidgets>
#include <QFutureWatcher>
namespace smartflow {
struct Editor::State {
    Editor* ui;
    EditorOptions options;
    Object doc, run;
    QList<Object> past, future;
    Cache cache;
    struct Job {
        std::shared_ptr<std::atomic_bool> stop;
        QFutureWatcher<Object>* watcher;
    };
    QList<Job> jobs;
    quint64 generation = 0;
    bool running = false, cancelling = false;
    Canvas* canvas = nullptr;
    QLabel *banner, *status, *zoomLabel, *defaultViewer = nullptr, *defaultResults = nullptr,
                                         *inspectReport = nullptr;
    QPushButton *runButton, *undoButton, *redoButton, *workflowButton;
    QMenu *files, *flows;
    QComboBox* choices;
    QWidget *dock, *graphPanel, *ganttPanel;
    QScrollArea* inspector;
    QTreeWidget* gantt;
    QLabel* ganttEmpty;
    QMap<QString, QWidget*> contents, frames;
    QList<QWidget*> handles;
    QMap<QString, QString> titles;
    Array shown;
    QString inspectorId;
    Object inspectorGraph;
    double timelineZoom = 1;
    bool constructing = true;
    QString autosaveRevision;
    QMap<QString, Object> library;
    State(Editor*, EditorOptions);
    ~State();
    void build();
    void buildGraph();
    void buildGantt();
    void arrange();
    void layoutDock();
    void refresh();
    void refreshInspector();
    void refreshRun();
    void refreshMenus();
    void apply(Object next, bool history = false);
    void editGraph(Object graph, Object positions, QString selection);
    void select(QString);
    void add(Object, QPointF);
    void erase(QString);
    void connectPorts(Object, Object, Object);
    void updateNode(Object);
    void setView(Object);
    void showIssue(QString);
    void invalidate();
    void begin();
    void store();
    void open(bool workspace);
    void save(bool workspace);
    void remember(QString, Object);
    QString libraryPath() const;
};
} // namespace smartflow
