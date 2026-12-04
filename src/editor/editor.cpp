#include "editor.h"
#include <smartflow/project.h>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>

namespace smartflow
{
Editor::Editor(EditorOptions o, QWidget* p) : QWidget(p), d(std::make_unique<State>(this, std::move(o)))
{
    d->build();
}

Editor::~Editor() = default;

Object Editor::workspace() const
{
    return d->doc;
}

Object Editor::graph() const
{
    return d->doc["graph"].toObject();
}

Object Editor::project() const
{
    return d->project;
}

Object Editor::lastRun() const
{
    return d->run;
}

bool Editor::loadDocument(Object doc)
{
    return d->load(doc);
}

bool Editor::setActiveGraph(QString id)
{
    return d->activate(id);
}

bool Editor::addGraph(Object graph)
{
    return d->addGraph(graph);
}

bool Editor::removeGraph(QString id)
{
    return d->removeGraph(id);
}

bool Editor::addComponent(Object component)
{
    return d->addComponent(component);
}

bool Editor::removeComponent(QString id, int version)
{
    return d->removeComponent(id, version);
}

QString Editor::createComponent(QStringList nodes, QString title, Object choice)
{
    return d->createComponent(nodes, title, choice);
}

QStringList Editor::insertComponent(Object component, bool asInstance)
{
    return d->insertComponent(component, asInstance);
}

bool Editor::expandInstance(QString nodeId)
{
    return d->expandInstance(nodeId);
}

bool Editor::useMode() const
{
    return viewValue(d->project, "use").toObject().value("mode") == "use";
}

void Editor::setUseMode(bool on)
{
    if (on != useMode())
        d->setUse("mode", on ? "use" : "build");
}

void Editor::setInputContext(Object ctx)
{
    if (ctx == d->options.context)
        return; // the displayed run already used this context
    d->invalidate();
    d->options.context = ctx;
    d->refresh();
}

ExecutionOptions Editor::executionOptions() const
{
    return d->options.execution;
}

void Editor::setExecutionOptions(ExecutionOptions options)
{
    d->setExecution(options);
}

bool Editor::liveUpdates() const
{
    return d->options.liveUpdates;
}

void Editor::setLiveUpdates(bool on)
{
    d->setLive(on);
}

void Editor::start()
{
    d->begin();
}

void Editor::cancel()
{
    d->cancelRun();
}

void Editor::undo()
{
    d->travel(true);
}

void Editor::redo()
{
    d->travel(false);
}

Editor::State::State(Editor* e, EditorOptions o)
    : ui(e), options(std::move(o)), project(readProject(options.initialDocument)), doc(workspaceOf(project))
{
    options.execution = boundedExecution(options.execution);
}

Editor::State::~State()
{
    // The widgets outlive this state until QWidget's destructor. Hiding the window can still commit a
    // typed thread count or end the edit of an inspector field, so the scheduling controls, the timer
    // the inspector and the Use panel are silenced first. The dialog goes while its callbacks can
    // still run.
    if (inspectorLive)
        *inspectorLive = false;
    if (useLive)
        *useLive = false;
    if (componentDialog)
    {
        componentDialog->disconnect();
        delete componentDialog.data();
    }
    for (QObject* object :
         QList<QObject*>{modeBox, threadBox, liveBox, liveTimer, modeSelector, useTool, useOutput, runSettingsButton})
        if (object)
            object->blockSignals(true);
    stopRuns();
}

void Editor::State::showIssue(QString message)
{
    banner->setText(message);
    banner->setVisible(!message.isEmpty());
    if (!message.isEmpty())
        emit ui->diagnostic(message);
}

bool Editor::State::refuse(QString message)
{
    refusal = message;
    showIssue(message);
    return false;
}
} // namespace smartflow
