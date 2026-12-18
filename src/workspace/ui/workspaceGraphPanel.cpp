#include "workspaceGraphPanel.h"
#include "../workspaceHelpers.h"
#include "../workspaceState.h"
#include "canvasWidget.h"
#include "widgetHelpers.h"
#include <smartflow/workflowWorkspaceWidget.h>
#include <QComboBox>
#include <QFrame>
#include <QToolButton>
#include <utility>

namespace smartflow
{
using widget_helpers::bar;
using widget_helpers::button;
using widget_helpers::column;

WorkspaceGraphPanel::WorkspaceGraphPanel(WorkspaceState& workspaceState, WorkflowWorkspaceWidget& workspaceWidget)
    : workspaceState(workspaceState), workspaceWidget(workspaceWidget)
{
}

QWidget& WorkspaceGraphPanel::build(std::function<void(const ViewerPort&)> viewPort,
                                    std::function<bool(const QString&, const ViewerPort&)> isViewingPort)
{
    auto panel{new QWidget};
    QVBoxLayout* layout{column(panel)};
    QHBoxLayout* tools{bar(layout)};
    auto choices{new QComboBox};
    choices->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    choices->setMinimumContentsLength(6);
    choices->addItem("Choose a step");
    for (const Step& step : workspaceState.registry.steps())
        choices->addItem(step.descriptor["title"].toString(), step.descriptor);
    tools->addWidget(choices, 1);
    QPushButton* addButton{
        button(tools, "Add node",
               [this, choices]
               {
                   const Object workspace{workspaceState.projectState.workspace()};
                   const auto pos{workspace.value("positions").toObject()};
                   const QString selection{workspace.value("selection").toString()};
                   const auto origin{pos[selection].toObject()};
                   QPointF position{origin["x"].toDouble(16), origin["y"].toDouble(20) + 156};
                   workspaceState.editing.add(choices->currentData().toJsonObject(), freeSpot(pos, position));
               })};
    addButton->setEnabled(false);
    connectStepChooser(choices, addButton);
    undoButton = button(tools, "Undo", [this] { workspaceWidget.undo(); });
    redoButton = button(tools, "Redo", [this] { workspaceWidget.redo(); });
    canvas = new CanvasWidget(workspaceState.registry, workspaceState.projectState.workspace());
    layout->addWidget(canvas, 1);
    canvas->select = [this](QString id) { workspaceState.editing.select(id); };
    canvas->viewPort = std::move(viewPort);
    canvas->isViewingPort = std::move(isViewingPort);
    canvas->remove = [this](QString id) { workspaceState.editing.erase(id); };
    canvas->message = [this](QString message) { workspaceState.showIssue(message); };
    canvas->setView = [this](QPointF offset, double scale) { workspaceState.editing.setView(offset, scale); };
    canvas->add = [this](Object stepType, QPointF position) { workspaceState.editing.add(stepType, position); };
    canvas->wire = [this](Object from, Object to, Object previous)
    { workspaceState.editing.connectPorts(from, to, previous); };
    canvas->moveNode = [this](QString id, QPointF point) { workspaceState.editing.moveNode(std::move(id), point); };
    auto toolsOverlay{new QFrame(canvas)};
    toolsOverlay->setFrameShape(QFrame::StyledPanel);
    toolsOverlay->setAutoFillBackground(true);
    auto bottom{new QHBoxLayout(toolsOverlay)};
    bottom->setContentsMargins(4, 4, 4, 4);
    bottom->setSpacing(4);
    canvas->viewTools = toolsOverlay;
    auto zoomButton{[this, bottom](const QString& text, const QString& name, double factor)
                    {
                        auto zoom{new QToolButton};
                        zoom->setText(text);
                        zoom->setAccessibleName(name);
                        zoom->setToolTip(name);
                        zoom->setFocusPolicy(Qt::StrongFocus);
                        bottom->addWidget(zoom);
                        connectZoomButton(zoom, factor);
                    }};
    zoomButton("−", "Zoom out", 1 / 1.2);
    zoomLabel = new QLabel;
    bottom->addWidget(zoomLabel);
    zoomButton("+", "Zoom in", 1.2);
    button(bottom, "Fit graph", [this] { canvas->fit(); });
    return *panel;
}

void WorkspaceGraphPanel::connectStepChooser(QComboBox* choices, QPushButton* addButton)
{
    QObject::connect(choices, &QComboBox::currentIndexChanged, &workspaceWidget,
                     [addButton](int index) { addButton->setEnabled(index > 0); });
}

void WorkspaceGraphPanel::connectZoomButton(QToolButton* zoom, double factor)
{
    QObject::connect(zoom, &QToolButton::clicked, &workspaceWidget,
                     [this, factor] { canvas->zoom(factor, canvas->rect().center()); });
}

void WorkspaceGraphPanel::refreshZoom()
{
    const double scale{workspaceState.projectState.workspace()["viewport"].toObject()["scale"].toDouble()};
    zoomLabel->setText(QString::number(qRound(scale * 100)) + "%");
}

void WorkspaceGraphPanel::refreshCanvas(bool documentChanged, bool viewChanged)
{
    if (documentChanged || viewChanged)
        canvas->setWorkspace(workspaceState.projectState.workspace(), documentChanged);
}

void WorkspaceGraphPanel::refreshHistory(bool canUndo, bool canRedo)
{
    undoButton->setEnabled(canUndo);
    redoButton->setEnabled(canRedo);
}

void WorkspaceGraphPanel::refreshProgress(const Object& reports)
{
    canvas->reports = reports;
    canvas->update();
}

void WorkspaceGraphPanel::resetInteraction()
{
    if (canvas)
        canvas->resetInteraction();
}
} // namespace smartflow
