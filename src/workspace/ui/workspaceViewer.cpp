#include "workspaceViewer.h"
#include "displayText.h"
#include "widgetHelpers.h"
#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <smartflow/stepRegistry.h>

namespace smartflow
{
namespace
{
QString primaryOutput(const Object& node, const Object& stepType, const Object& outputs)
{
    const auto single{stepType.value("output").toObject().value("port").toString()};
    if (!single.isEmpty())
        return single;
    const auto exposed{node.value("component").toObject().value("outputs").toArray()};
    if (isInstance(node) && !exposed.isEmpty())
        return exposed.first().toObject().value("id").toString();
    return outputs.keys().value(0);
}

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

ViewerDisplay portDisplay(const Object& graph, const QString& nodeId, const ViewerPort& port, const Object& ports,
                          const Object& report)
{
    ViewerDisplay view;
    view.label = QString("%1 · %2: %3").arg(nodeId, port.output ? "Output" : "Input", port.name);
    view.image = ports.value(port.name) == "image@1";
    const Object source{port.output ? endpoint(nodeId, port.name) : inputSource(graph, nodeId, port.name)};
    if (source.isEmpty())
    {
        view.status = "Input is disconnected.";
        return view;
    }
    if (report.value("graph").toObject() != graph)
    {
        view.status = port.output ? "Run the pipeline to view its output" : "Run the pipeline to view this input";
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
        else if (report.value("phase") == "running")
            view.status = "Waiting for value…";
        else
            view.status = "No value available for this port.";
    }
    return view;
}
} // namespace

WorkspaceViewer::WorkspaceViewer(const Registry& registry) : registry(registry) {}

QWidget& WorkspaceViewer::viewerOrDefault(QWidget* viewer)
{
    if (viewer)
    {
        customViewer = viewer;
        return *viewer;
    }

    auto panel{new QWidget};
    QVBoxLayout* layout{widget_helpers::column(panel, 8)};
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

bool WorkspaceViewer::supportsPorts() const
{
    return defaultViewer || dynamic_cast<NodePortViewer*>(customViewer.data());
}

bool WorkspaceViewer::isViewingPort(const QString& nodeId, const ViewerPort& port) const
{
    return selectedNode == nodeId && selectedPort.name == port.name && selectedPort.output == port.output;
}

void WorkspaceViewer::refresh(const Object& graph, const QString& nodeId, const Object& report)
{
    if (!supportsPorts())
        return;
    const bool nodeChanged{selectedNode != nodeId};
    if (nodeChanged || displayGraph != graph)
    {
        selectedNode = nodeId;
        displayGraph = graph;
        displayNode = findNode(graph, nodeId);
        stepType = displayNode.isEmpty() ? Object{} : stepTypeOf(registry, displayNode);
    }
    if (displayNode.isEmpty())
    {
        selectedPort = {};
        display({{}, "Select a node to view its ports."});
        return;
    }

    if (stepType.isEmpty())
    {
        selectedPort = {};
        display({nodeId, "Step type unavailable."});
        return;
    }
    const auto inputs{stepType.value("inputs").toObject()};
    const Object outputs{outputsOf(stepType)};
    if (nodeChanged || !(selectedPort.output ? outputs : inputs).contains(selectedPort.name))
        selectedPort = {primaryOutput(displayNode, stepType, outputs), true};
    if (selectedPort.name.isEmpty())
    {
        display({nodeId, "This node has no output ports."});
        return;
    }
    display(portDisplay(graph, nodeId, selectedPort, selectedPort.output ? outputs : inputs, report));
}

void WorkspaceViewer::choosePort(const ViewerPort& port)
{
    selectedPort = port;
}

void WorkspaceViewer::resetSelection()
{
    displayGraph = {};
    displayNode = {};
    stepType = {};
    selectedNode.clear();
    selectedPort = {};
}

void WorkspaceViewer::display(const ViewerDisplay& view)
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
