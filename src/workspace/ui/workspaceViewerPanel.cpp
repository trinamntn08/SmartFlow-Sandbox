#include "workspaceViewerPanel.h"
#include "../../flow/execution/runStatus.h"
#include "displayText.h"
#include "layoutMetrics.h"
#include "widgetHelpers.h"
#include <smartflow/component.h>
#include <smartflow/graphData.h>

namespace smartflow
{
namespace
{
Object inputSource(const Object& graph, const QString& nodeId, const QString& port)
{
    for (const QJsonValue& value : graph.value("edges").toArray())
    {
        const auto edge{value.toObject()};
        const auto target{edge.value("to").toObject()};
        if (target.value("node") == nodeId && target.value("port") == port)
            return edge.value("from").toObject();
    }
    return {};
}

ViewerDisplay portDisplay(const Object& graph, const QString& nodeId, const ViewerPort& port, const QString& type,
                          const Object& report)
{
    ViewerDisplay view;
    view.label = QString("%1 · %2: %3").arg(nodeId, port.output ? "Output" : "Input", port.name);
    view.image = type == "image@1";
    const Object source{port.output ? endpoint(nodeId, port.name) : inputSource(graph, nodeId, port.name)};
    if (source.isEmpty())
    {
        view.status = "Input is disconnected.";
        return view;
    }
    if (report.value("graph").toObject() != graph)
    {
        view.status = port.output ? noRunText : "Run the pipeline to view this input";
        return view;
    }
    const auto producer{source.value("node").toString()};
    const auto values{report.value("values").toObject().value(producer).toObject()};
    view.value = values.value(source.value("port").toString());
    if (view.value.isUndefined())
    {
        const auto reason{report.value("nodes").toObject().value(producer).toObject().value("reason").toString()};
        if (!reason.isEmpty())
            view.status = reason;
        else if (detail::phaseFromText(report.value("phase").toString()) == detail::RunPhase::Running)
            view.status = "Waiting for value…";
        else
            view.status = "No value available for this port.";
    }
    return view;
}
} // namespace

WorkspaceViewerPanel::WorkspaceViewerPanel(const Registry& registry) : registry(registry) {}

QWidget& WorkspaceViewerPanel::viewerOrDefault(QWidget* viewer)
{
    if (viewer)
    {
        customViewer = viewer;
        return *viewer;
    }

    auto panel{new QWidget};
    QVBoxLayout* layout{widget_helpers::column(panel, metrics::sectionSpacing)};
    portLabel = widget_helpers::plainLabel({}, panel);
    portLabel->setObjectName("viewedPort");
    portLabel->setWordWrap(true);
    layout->addWidget(portLabel);
    defaultViewer = widget_helpers::plainLabel({}, panel);
    defaultViewer->setAlignment(Qt::AlignCenter);
    defaultViewer->setWordWrap(true);
    defaultViewer->setObjectName("resultValue");
    widget_helpers::emphasize(*defaultViewer);
    layout->addWidget(defaultViewer, 1);
    return *panel;
}

bool WorkspaceViewerPanel::supportsPorts() const
{
    return defaultViewer || dynamic_cast<NodePortViewer*>(customViewer.data());
}

bool WorkspaceViewerPanel::isViewingPort(const QString& nodeId, const ViewerPort& port) const
{
    return selectedNode == nodeId && selectedPort.name == port.name && selectedPort.output == port.output;
}

void WorkspaceViewerPanel::refresh(const Object& graph, const QString& nodeId, const Object& report)
{
    if (!supportsPorts())
        return;
    const bool nodeChanged{selectedNode != nodeId};
    if (nodeChanged || displayGraph != graph)
    {
        selectedNode = nodeId;
        displayGraph = graph;
        displayNode = findNode(graph, nodeId);
        step = stepOf(registry, displayNode);
    }
    if (displayNode.isEmpty())
    {
        selectedPort = {};
        display({{}, "Select a node to view its ports."});
        return;
    }

    if (!step)
    {
        selectedPort = {};
        display({nodeId, "Step type unavailable."});
        return;
    }
    const Port* port{findPort(selectedPort.output ? step->outputs : step->inputs, selectedPort.name)};
    if (nodeChanged || !port)
    {
        // The first declared output is the primary one.
        port = step->outputs.isEmpty() ? nullptr : &step->outputs.first();
        selectedPort = {port ? port->name : QString{}, true};
    }
    if (!port)
    {
        display({nodeId, "This node has no output ports."});
        return;
    }
    display(portDisplay(graph, nodeId, selectedPort, port->type, report));
}

void WorkspaceViewerPanel::choosePort(const ViewerPort& port)
{
    selectedPort = port;
}

void WorkspaceViewerPanel::resetSelection()
{
    displayGraph = {};
    displayNode = {};
    step.reset();
    selectedNode.clear();
    selectedPort = {};
}

void WorkspaceViewerPanel::display(const ViewerDisplay& view)
{
    if (defaultViewer)
    {
        portLabel->setText(view.label);
        portLabel->setVisible(!view.label.isEmpty());
        defaultViewer->setText(view.value.isUndefined() ? view.status : valueText(view.value));
    }
    else if (auto* viewer = dynamic_cast<NodePortViewer*>(customViewer.data()))
        viewer->displayNodePort(view);
}
} // namespace smartflow
