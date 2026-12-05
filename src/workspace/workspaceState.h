#pragma once
#include "ui/workspaceWidget.h"
#include "workspaceEditing.h"
#include "workspaceExecution.h"
#include "workspaceFiles.h"
#include "workspaceComponentCommands.h"
#include "ui/gantt.h"
#include "ui/inspection.h"
#include "ui/workspaceComponents.h"
#include "ui/workspaceLayout.h"
#include "ui/workspaceUse.h"
#include <QPointF>
#include <QPointer>

QT_BEGIN_NAMESPACE
class QAction;
class QActionGroup;
class QCheckBox;
class QComboBox;
class QDialog;
template <typename T> class QFutureWatcher;
class QHBoxLayout;
class QLabel;
class QMenu;
class QPushButton;
class QScrollArea;
class QSpinBox;
class QTimer;
class QTreeWidget;
class QVBoxLayout;
QT_END_NAMESPACE

namespace smartflow
{
class CanvasWidget;

/// @brief Holds project data, undo history, and widgets, and coordinates edits, runs, and recovery.
struct WorkspaceState
{
    WorkspaceWidget* ui;
    Registry registry;
    QMap<QString, Object> presets;
    QString autosaveFile;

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
    };

    ProjectState projectState;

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

    /// @brief References the Qt controls and tracks what they display.
    struct WorkspaceWidgets
    {
        QString viewerTitle;
        QWidget* hostViewer{nullptr};
        QWidget* hostResults{nullptr};

        // Header and run settings
        QLabel* banner{nullptr};
        QLabel* status{nullptr};
        QPushButton* runButton{nullptr};
        QComboBox* modeSelector{nullptr};
        QPushButton* runSettingsButton{nullptr};
        QWidget* runSettings{nullptr};
        QComboBox* modeBox{nullptr};
        QSpinBox* threadBox{nullptr};
        QLabel* threadLabel{nullptr};
        QCheckBox* liveBox{nullptr};

        // File, graph, workflow, and component menus
        QPushButton* graphButton{nullptr};
        QMenu* files{nullptr};
        QMenu* flows{nullptr};
        QMenu* graphs{nullptr};
        QMenu* graphChoices{nullptr};
        QMenu* componentMenu{nullptr};
        QActionGroup* graphGroup{nullptr};
        QAction* workflowSeparator{nullptr};
        QMap<QString, Object> workflowsShown;
        QList<QAction*> workflowActions;
        QAction* newGraphAction{nullptr};
        QAction* removeGraphAction{nullptr};
        // Refresh the component menus when the library or selected step changes.
        QMenu* insertMenu{nullptr};
        QMenu* removeMenu{nullptr};
        QMenu* exportMenu{nullptr};
        QAction* expandAction{nullptr};
        QAction* updateAction{nullptr};
        QAction* copyAction{nullptr};
        Object componentsShown;
        QPointer<QDialog> componentDialog;

        // Canvas, dock, and output panels
        CanvasWidget* canvas{nullptr};
        QComboBox* choices{nullptr};
        QLabel* zoomLabel{nullptr};
        QPushButton* undoButton{nullptr};
        QPushButton* redoButton{nullptr};
        QWidget* dock{nullptr};
        QWidget* graphPanel{nullptr};
        QLabel* defaultViewer{nullptr};
        QLabel* defaultResults{nullptr};
        QMap<QString, QWidget*> contents;
        QMap<QString, QWidget*> frames;
        QList<QWidget*> handles;
        QMap<QString, QString> titles;
        Array shown;
        Array arranged; // the panel arrangement already applied to the dock
        bool arrangedUse{false};

        // Inspector and execution timeline
        QScrollArea* inspector{nullptr};
        QLabel* inspectReport{nullptr};
        // Turn off these callbacks when the inspector body or workspace state goes away.
        std::shared_ptr<bool> inspectorLive;
        QString inspectorId;
        Object inspectorGraph;
        QWidget* ganttPanel{nullptr};
        QTreeWidget* gantt{nullptr};
        QLabel* ganttEmpty{nullptr};
        double timelineZoom{1};

        // Use mode: one instance of the active graph as a tool. What the graph's view saves under "use"
        // decides what is shown; the widgets follow it in refreshUse.
        QComboBox* useTool{nullptr};
        QComboBox* useOutput{nullptr};
        QWidget* usePanel{nullptr};
        QWidget* useBody{nullptr};
        QWidget* useControls{nullptr};
        QLabel* useEmpty{nullptr};
        QLabel* useResult{nullptr};
        QLabel* useProgress{nullptr};
        QLabel* useIssue{nullptr};
        QPushButton* useUndo{nullptr};
        QPushButton* useRedo{nullptr};

        QList<WorkspaceInspection::Field> useFields;
        Object useShown;               // the tool and controls already displayed
        std::shared_ptr<bool> useLive; // invalidates callbacks from the old Use panel controls
        bool announcedUse{false};
    };

    WorkspaceWidgets widgets;

    bool constructing{true};
    QString autosaveRevision;
    QString refusal; // why the last refused change was refused
    QMap<QString, Object> library;
    WorkspaceEditing editing;
    WorkspaceExecution execution;
    WorkspaceFiles files;
    WorkspaceLayout layout;
    WorkspaceComponents componentsMenu;
    WorkspaceComponentCommands componentCommands;
    WorkspaceUse use;
    WorkspaceInspection inspection;
    WorkspaceGantt gantt;

    WorkspaceState(WorkspaceWidget* workspace, WorkspaceWidgetOptions startupOptions);
    ~WorkspaceState();
    void showIssue(QString);
    bool refuse(QString);
};
} // namespace smartflow
