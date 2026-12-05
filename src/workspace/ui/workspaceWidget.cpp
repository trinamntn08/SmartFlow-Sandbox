#include "workspaceWidget.h"
#include "../workspaceState.h"
#include <smartflow/workflowProject.h>
#include <utility>

namespace smartflow
{
WorkspaceWidget::WorkspaceWidget(WorkspaceWidgetOptions options, QWidget* parent)
    : QWidget(parent), state(std::make_unique<WorkspaceState>(this, std::move(options)))
{
    state->layout.build();
}

WorkspaceWidget::~WorkspaceWidget() = default;

Object WorkspaceWidget::workspace() const
{
    return state->projectState.activeWorkspace;
}

Object WorkspaceWidget::graph() const
{
    return state->projectState.activeWorkspace["graph"].toObject();
}

Object WorkspaceWidget::project() const
{
    return state->projectState.project;
}

Object WorkspaceWidget::lastRun() const
{
    return state->runState.report;
}

bool WorkspaceWidget::loadDocument(Object workflowData)
{
    return state->editing.load(workflowData);
}

bool WorkspaceWidget::setActiveGraph(QString id)
{
    return state->editing.activate(id);
}

bool WorkspaceWidget::addGraph(Object graph)
{
    return state->editing.addGraph(graph);
}

bool WorkspaceWidget::removeGraph(QString id)
{
    return state->editing.removeGraph(id);
}

bool WorkspaceWidget::addComponent(Object component)
{
    return state->componentCommands.addComponent(component);
}

bool WorkspaceWidget::removeComponent(QString id, int version)
{
    return state->componentCommands.removeComponent(id, version);
}

QString WorkspaceWidget::createComponent(QStringList nodes, QString title, Object choice)
{
    return state->componentCommands.createComponent(nodes, title, choice);
}

QStringList WorkspaceWidget::insertComponent(Object component, bool asInstance)
{
    return state->componentCommands.insertComponent(component, asInstance);
}

bool WorkspaceWidget::expandInstance(QString nodeId)
{
    return state->componentCommands.expandInstance(nodeId);
}

bool WorkspaceWidget::useMode() const
{
    return viewValue(state->projectState.project, "use").toObject().value("mode") == "use";
}

void WorkspaceWidget::setUseMode(bool on)
{
    if (on != useMode())
        state->editing.setUse("mode", on ? "use" : "build");
}

void WorkspaceWidget::setInputContext(Object ctx)
{
    if (ctx == state->runState.context)
        return; // the displayed run already used this context
    state->execution.invalidate();
    state->runState.context = ctx;
    state->layout.refresh();
}

ExecutionOptions WorkspaceWidget::executionOptions() const
{
    return state->runState.execution;
}

void WorkspaceWidget::setExecutionOptions(ExecutionOptions options)
{
    state->execution.setExecution(options);
}

bool WorkspaceWidget::liveUpdates() const
{
    return state->runState.liveUpdates;
}

void WorkspaceWidget::setLiveUpdates(bool on)
{
    state->execution.setLive(on);
}

void WorkspaceWidget::start()
{
    state->execution.begin();
}

void WorkspaceWidget::cancel()
{
    state->execution.cancelRun();
}

void WorkspaceWidget::undo()
{
    state->editing.travel(true);
}

void WorkspaceWidget::redo()
{
    state->editing.travel(false);
}
} // namespace smartflow
