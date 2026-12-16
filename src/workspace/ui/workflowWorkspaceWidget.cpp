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
        // Qt child widgets can still report focus changes when the editor closes.
        if (view)
            view->detach();
    }

    // Keep the view alive until state has stopped its execution worker.
    std::unique_ptr<WorkspaceUi> view;
    WorkspaceState state;
};

WorkflowWorkspaceWidget::WorkflowWorkspaceWidget(WorkflowWorkspaceWidgetOptions options, QWidget* parent)
    : QWidget(parent)
{
    // The widgets take the Viewer and Results panels; the state takes the rest of the options.
    QString viewerTitle{std::move(options.viewerTitle)};
    QWidget* viewer{options.viewer};
    QWidget* results{options.results};
    impl = std::make_unique<Private>(WorkspaceStartup{
        std::move(options.registry), std::move(options.presets), std::move(options.initialWorkflowData),
        std::move(options.context), std::move(options.autosaveFile), options.execution, options.liveUpdates});
    WorkspaceState& state{impl->state};
    connect(&state, &WorkspaceState::workspaceChanged, this, &WorkflowWorkspaceWidget::workspaceChanged);
    connect(&state, &WorkspaceState::projectChanged, this, &WorkflowWorkspaceWidget::projectChanged);
    connect(&state, &WorkspaceState::useModeChanged, this, &WorkflowWorkspaceWidget::useModeChanged);
    connect(&state, &WorkspaceState::selectionChanged, this, &WorkflowWorkspaceWidget::selectionChanged);
    connect(&state, &WorkspaceState::progress, this, &WorkflowWorkspaceWidget::progress);
    connect(&state, &WorkspaceState::finished, this, &WorkflowWorkspaceWidget::finished);
    connect(&state, &WorkspaceState::lastRunInvalidated, this, &WorkflowWorkspaceWidget::lastRunInvalidated);
    connect(&state, &WorkspaceState::diagnostic, this, &WorkflowWorkspaceWidget::diagnostic);
    impl->view = std::make_unique<WorkspaceUi>(state, *this, std::move(viewerTitle), viewer, results);
    WorkspaceUi* view{impl->view.get()};
    // Apply each UI update before state continues the edit or run notification.
    connect(
        &state, &WorkspaceState::workspaceUpdated, this, [view](WorkspaceChanges changes) { view->refresh(changes); },
        Qt::DirectConnection);
    connect(
        &state, &WorkspaceState::workspaceAboutToBeReplaced, this, [view] { view->discardDrafts(); },
        Qt::DirectConnection);
    connect(
        &state, &WorkspaceState::runStateChanged, this, [view] { view->refreshRunState(); }, Qt::DirectConnection);
    connect(
        &state, &WorkspaceState::runProgressChanged, this, [view] { view->refreshProgress(); }, Qt::DirectConnection);
    connect(
        &state, &WorkspaceState::schedulingChanged, this, [view] { view->syncScheduling(); }, Qt::DirectConnection);
    connect(
        &state, &WorkspaceState::workflowExported, this, [view] { view->refreshMenus(); }, Qt::DirectConnection);
    connect(
        &state, &WorkspaceState::issueChanged, this, [view](const QString& message) { view->showIssue(message); },
        Qt::DirectConnection);
    connect(
        &state, &WorkspaceState::recoveryIssueChanged, this,
        [view](const QString& message) { view->showRecoveryIssue(message); }, Qt::DirectConnection);
    view->layout.build();
    state.execution.startInitialLiveRun();
}

WorkflowWorkspaceWidget::~WorkflowWorkspaceWidget() = default;

Object WorkflowWorkspaceWidget::workspace() const
{
    return impl->state.projectState.workspace();
}

Object WorkflowWorkspaceWidget::graph() const
{
    return impl->state.graph();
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
        impl->state.editing.setUse("mode", on ? "use" : "build");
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
    impl->state.editing.travel(true);
}

void WorkflowWorkspaceWidget::redo()
{
    impl->state.editing.travel(false);
}
} // namespace smartflow
