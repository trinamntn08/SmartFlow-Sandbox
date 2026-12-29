#include "workspaceGraphPanel.h"
#include "../../flow/persistence/projectView.h"
#include "../workspaceState.h"
#include "canvasWidget.h"
#include "layoutMetrics.h"
#include "widgetHelpers.h"
#include <smartflow/stepRegistry.h>
#include <QComboBox>
#include <QFrame>
#include <QToolButton>
#include <utility>

namespace smartflow
{
namespace view_keys = detail::project_view;
using widget_helpers::bar;
using widget_helpers::button;
using widget_helpers::column;

WorkspaceGraphPanel::WorkspaceGraphPanel(WorkspaceState& workspaceState, QWidget& workspaceWidget)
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
    choices->setAccessibleName("Step to add");
    choices->addItem("Choose a step");
    for (const Step& step : workspaceState.registry.steps())
        choices->addItem(step.title, ref(step.id, step.version));
    tools->addWidget(choices, 1);
    QPushButton* addButton{button(
        tools, "Add node", [this, choices] { workspaceState.editing.addNode(choices->currentData().toJsonObject()); })};
    addButton->setEnabled(false);
    connectStepChooser(choices, addButton);
    undoButton = button(tools, "Undo", [this] { workspaceState.editing.travel(WorkspaceHistory::Direction::Undo); });
    redoButton = button(tools, "Redo", [this] { workspaceState.editing.travel(WorkspaceHistory::Direction::Redo); });
    canvas = new CanvasWidget(workspaceState.registry, workspaceState.projectState.workspace());
    layout->addWidget(canvas, 1);
    canvas->select = [this](QString id) { workspaceState.editing.requestSelection(id); };
    canvas->viewPort = std::move(viewPort);
    canvas->isViewingPort = std::move(isViewingPort);
    canvas->remove = [this](QString id) { workspaceState.editing.removeNode(id); };
    canvas->message = [this](QString message) { workspaceState.showIssue(message); };
    canvas->setView = [this](QPointF offset, double scale) { workspaceState.editing.setView(offset, scale); };
    canvas->add = [this](Object stepType, QPointF position) { workspaceState.editing.addNode(stepType, position); };
    canvas->wire = [this](Object from, Object to, Object previous)
    { workspaceState.editing.connectPorts(from, to, previous); };
    canvas->moveNode = [this](QString id, QPointF point) { workspaceState.editing.moveNode(std::move(id), point); };
    auto toolsOverlay{new QFrame(canvas)};
    toolsOverlay->setFrameShape(QFrame::StyledPanel);
    toolsOverlay->setAutoFillBackground(true);
    auto bottom{new QHBoxLayout(toolsOverlay)};
    bottom->setContentsMargins(metrics::tightSpacing, metrics::tightSpacing, metrics::tightSpacing,
                               metrics::tightSpacing);
    bottom->setSpacing(metrics::tightSpacing);
    canvas->setViewTools(toolsOverlay);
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
    zoomButton("−", "Zoom out", 1 / view_keys::buttonZoom);
    zoomLabel = new QLabel;
    bottom->addWidget(zoomLabel);
    zoomButton("+", "Zoom in", view_keys::buttonZoom);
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
    const Object view{workspaceState.projectState.workspace()};
    const double scale{view.value(view_keys::viewportKey).toObject().value("scale").toDouble()};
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
    canvas->setReports(reports);
}

void WorkspaceGraphPanel::resetInteraction()
{
    if (canvas)
        canvas->resetInteraction();
}
} // namespace smartflow
