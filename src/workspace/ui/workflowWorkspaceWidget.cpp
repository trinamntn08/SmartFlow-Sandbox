#include "workflowWorkspaceWidget.h"
#include "../workspaceState.h"
#include "workspaceUi.h"
#include <utility>

namespace smartflow
{
struct WorkflowWorkspaceWidget::Private
{
    explicit Private(WorkspaceStartup startup) : state(std::move(startup)) {}

    ~Private()
    {
        // Qt child widgets can still report focus changes when the workspace widget closes.
        if (view)
            view->detach();
    }

    void connectSignals(WorkflowWorkspaceWidget& workspaceWidget);

    // Keep the view alive until state has stopped its execution worker.
    std::unique_ptr<WorkspaceUi> view;
    WorkspaceState state;
};

void WorkflowWorkspaceWidget::Private::connectSignals(WorkflowWorkspaceWidget& workspaceWidget)
{
    QObject::connect(&state, &WorkspaceState::documentOpened, &workspaceWidget,
                     &WorkflowWorkspaceWidget::documentOpened);
    QObject::connect(&state, &WorkspaceState::workspaceChanged, &workspaceWidget,
                     &WorkflowWorkspaceWidget::workspaceChanged);
    QObject::connect(&state, &WorkspaceState::projectChanged, &workspaceWidget,
                     &WorkflowWorkspaceWidget::projectChanged);
    QObject::connect(&state, &WorkspaceState::useModeChanged, &workspaceWidget,
                     &WorkflowWorkspaceWidget::useModeChanged);
    QObject::connect(&state, &WorkspaceState::selectionChanged, &workspaceWidget,
                     &WorkflowWorkspaceWidget::selectionChanged);
    QObject::connect(&state, &WorkspaceState::progress, &workspaceWidget, &WorkflowWorkspaceWidget::progress);
    QObject::connect(&state, &WorkspaceState::finished, &workspaceWidget, &WorkflowWorkspaceWidget::finished);
    QObject::connect(&state, &WorkspaceState::lastRunInvalidated, &workspaceWidget,
                     &WorkflowWorkspaceWidget::lastRunInvalidated);
    QObject::connect(&state, &WorkspaceState::diagnostic, &workspaceWidget, &WorkflowWorkspaceWidget::diagnostic);

    WorkspaceUi* workspaceView{view.get()};
    // Apply each UI update before state continues the edit or run notification.
    QObject::connect(
        &state, &WorkspaceState::workspaceUpdated, &workspaceWidget,
        [workspaceView](WorkspaceChanges changes) { workspaceView->refresh(changes); }, Qt::DirectConnection);
    QObject::connect(
        &state, &WorkspaceState::workspaceAboutToBeReplaced, &workspaceWidget,
        [workspaceView] { workspaceView->discardDrafts(); }, Qt::DirectConnection);
    QObject::connect(
        &state, &WorkspaceState::runStateChanged, &workspaceWidget,
        [workspaceView] { workspaceView->refreshRunState(); }, Qt::DirectConnection);
    QObject::connect(
        &state, &WorkspaceState::runProgressChanged, &workspaceWidget,
        [workspaceView] { workspaceView->refreshProgress(); }, Qt::DirectConnection);
    QObject::connect(
        &state, &WorkspaceState::schedulingChanged, &workspaceWidget,
        [workspaceView] { workspaceView->syncScheduling(); }, Qt::DirectConnection);
    QObject::connect(
        &state, &WorkspaceState::workflowExported, &workspaceWidget, [workspaceView] { workspaceView->refreshMenus(); },
        Qt::DirectConnection);
}

WorkflowWorkspaceWidget::WorkflowWorkspaceWidget(WorkflowWorkspaceWidgetOptions options, QWidget* parent)
    : QWidget(parent)
{
    // The workspace adopts the supplied Viewer widget through Qt parenting.
    QString viewerTitle{std::move(options.viewerTitle)};
    QWidget* viewer{options.viewer};
    impl = std::make_unique<Private>(WorkspaceStartup{
        std::move(options.registry), std::move(options.presets), std::move(options.initialWorkflowData),
        std::move(options.context), std::move(options.autosaveFile), options.execution, options.liveUpdates});
    const WorkspaceState::RestoreIssues issues{impl->state.restore()};
    impl->view = std::make_unique<WorkspaceUi>(impl->state, *this, std::move(viewerTitle));
    impl->connectSignals(*this);
    impl->view->build(*this, viewer);
    impl->state.viewsReady(issues);
}

WorkflowWorkspaceWidget::~WorkflowWorkspaceWidget() = default;

Object WorkflowWorkspaceWidget::workspace() const
{
    return impl->state.projectState.workspace();
}

Object WorkflowWorkspaceWidget::activeGraph() const
{
    return impl->state.activeGraph();
}

Object WorkflowWorkspaceWidget::project() const
{
    return impl->state.projectState.project();
}

Object WorkflowWorkspaceWidget::lastRun() const
{
    return impl->state.execution.report();
}

bool WorkflowWorkspaceWidget::loadDocument(Object workflowData)
{
    return impl->state.editing.load(workflowData);
}

bool WorkflowWorkspaceWidget::setActiveGraph(QString id)
{
    return impl->state.editing.activate(id);
}

bool WorkflowWorkspaceWidget::selectNode(QString id)
{
    return impl->view->selectFromHost(std::move(id));
}

bool WorkflowWorkspaceWidget::addGraph(Object graph)
{
    return impl->state.editing.addGraph(graph);
}

bool WorkflowWorkspaceWidget::removeGraph(QString id)
{
    return impl->state.editing.removeGraph(id);
}

bool WorkflowWorkspaceWidget::addComponent(Object component)
{
    return impl->state.componentCommands.addComponent(component);
}

bool WorkflowWorkspaceWidget::removeComponent(QString id, int version)
{
    return removeComponentVersion(std::move(id), version);
}

bool WorkflowWorkspaceWidget::removeComponentVersion(QString id, qint64 version)
{
    return impl->state.componentCommands.removeComponent(std::move(id), version);
}

QString WorkflowWorkspaceWidget::createComponent(QStringList nodes, QString title, Object choice)
{
    return impl->state.componentCommands.createComponent(nodes, title, choice);
}

QStringList WorkflowWorkspaceWidget::insertComponent(Object component, bool asInstance)
{
    return impl->state.componentCommands.insertComponent(component, asInstance);
}

bool WorkflowWorkspaceWidget::expandInstance(QString nodeId)
{
    return impl->state.componentCommands.expandInstance(nodeId);
}

bool WorkflowWorkspaceWidget::useMode() const
{
    return impl->state.useMode();
}

void WorkflowWorkspaceWidget::setUseMode(bool on)
{
    if (on != useMode())
    {
        if (on)
            impl->state.editing.setUseMode();
        else
            impl->state.editing.setBuildMode();
    }
}

void WorkflowWorkspaceWidget::setInputContext(Object ctx)
{
    impl->state.execution.setInputContext(std::move(ctx));
}

ExecutionOptions WorkflowWorkspaceWidget::executionOptions() const
{
    return impl->state.execution.options();
}

void WorkflowWorkspaceWidget::setExecutionOptions(ExecutionOptions options)
{
    impl->state.execution.setExecution(options);
}

bool WorkflowWorkspaceWidget::liveUpdates() const
{
    return impl->state.execution.liveUpdates();
}

void WorkflowWorkspaceWidget::setLiveUpdates(bool on)
{
    impl->state.execution.setLive(on);
}

void WorkflowWorkspaceWidget::start()
{
    impl->state.execution.start();
}

void WorkflowWorkspaceWidget::cancel()
{
    impl->state.execution.cancelRun();
}

void WorkflowWorkspaceWidget::undo()
{
    impl->state.editing.travel(WorkspaceHistory::Direction::Undo);
}

void WorkflowWorkspaceWidget::redo()
{
    impl->state.editing.travel(WorkspaceHistory::Direction::Redo);
}
} // namespace smartflow
