#include "workflowWorkspaceWidget.h"
#include "../workspaceState.h"
#include "workspaceUi.h"
#include <utility>

namespace smartflow
{
WorkflowWorkspaceWidget::WorkflowWorkspaceWidget(WorkflowWorkspaceWidgetOptions options, QWidget* parent)
    : QWidget(parent)
{
    // The widgets take the Viewer and Results panels; the state takes the rest of the options.
    QString viewerTitle{options.viewerTitle};
    QWidget* viewer{options.viewer};
    QWidget* results{options.results};
    state = std::make_unique<WorkspaceState>(std::move(options));
    connect(state.get(), &WorkspaceState::workspaceChanged, this, &WorkflowWorkspaceWidget::workspaceChanged);
    connect(state.get(), &WorkspaceState::projectChanged, this, &WorkflowWorkspaceWidget::projectChanged);
    connect(state.get(), &WorkspaceState::useModeChanged, this, &WorkflowWorkspaceWidget::useModeChanged);
    connect(state.get(), &WorkspaceState::selectionChanged, this, &WorkflowWorkspaceWidget::selectionChanged);
    connect(state.get(), &WorkspaceState::progress, this, &WorkflowWorkspaceWidget::progress);
    connect(state.get(), &WorkspaceState::finished, this, &WorkflowWorkspaceWidget::finished);
    connect(state.get(), &WorkspaceState::diagnostic, this, &WorkflowWorkspaceWidget::diagnostic);
    auto view{std::make_unique<WorkspaceUi>(*state, *this, std::move(viewerTitle), viewer, results)};
    WorkspaceUi& built{*view};
    state->view = std::move(view);
    built.layout.build();
    state->execution.startInitialLiveRun();
}

WorkflowWorkspaceWidget::~WorkflowWorkspaceWidget() = default;

Object WorkflowWorkspaceWidget::workspace() const
{
    return state->projectState.workspace();
}

Object WorkflowWorkspaceWidget::graph() const
{
    return state->graph();
}

Object WorkflowWorkspaceWidget::project() const
{
    return state->projectState.project();
}

Object WorkflowWorkspaceWidget::lastRun() const
{
    return state->execution.report();
}

bool WorkflowWorkspaceWidget::loadDocument(Object workflowData)
{
    return state->editing.load(workflowData);
}

bool WorkflowWorkspaceWidget::setActiveGraph(QString id)
{
    return state->editing.activate(id);
}

bool WorkflowWorkspaceWidget::addGraph(Object graph)
{
    return state->editing.addGraph(graph);
}

bool WorkflowWorkspaceWidget::removeGraph(QString id)
{
    return state->editing.removeGraph(id);
}

bool WorkflowWorkspaceWidget::addComponent(Object component)
{
    return state->componentCommands.addComponent(component);
}

bool WorkflowWorkspaceWidget::removeComponent(QString id, int version)
{
    return state->componentCommands.removeComponent(id, version);
}

QString WorkflowWorkspaceWidget::createComponent(QStringList nodes, QString title, Object choice)
{
    return state->componentCommands.createComponent(nodes, title, choice);
}

QStringList WorkflowWorkspaceWidget::insertComponent(Object component, bool asInstance)
{
    return state->componentCommands.insertComponent(component, asInstance);
}

bool WorkflowWorkspaceWidget::expandInstance(QString nodeId)
{
    return state->componentCommands.expandInstance(nodeId);
}

bool WorkflowWorkspaceWidget::useMode() const
{
    return state->useMode();
}

void WorkflowWorkspaceWidget::setUseMode(bool on)
{
    if (on != useMode())
        state->editing.setUse("mode", on ? "use" : "build");
}

void WorkflowWorkspaceWidget::setInputContext(Object ctx)
{
    state->execution.setInputContext(std::move(ctx));
}

ExecutionOptions WorkflowWorkspaceWidget::executionOptions() const
{
    return state->execution.options();
}

void WorkflowWorkspaceWidget::setExecutionOptions(ExecutionOptions options)
{
    state->execution.setExecution(options);
}

bool WorkflowWorkspaceWidget::liveUpdates() const
{
    return state->execution.liveUpdates();
}

void WorkflowWorkspaceWidget::setLiveUpdates(bool on)
{
    state->execution.setLive(on);
}

void WorkflowWorkspaceWidget::start()
{
    state->execution.start();
}

void WorkflowWorkspaceWidget::cancel()
{
    state->execution.cancelRun();
}

void WorkflowWorkspaceWidget::undo()
{
    state->editing.travel(true);
}

void WorkflowWorkspaceWidget::redo()
{
    state->editing.travel(false);
}
} // namespace smartflow
