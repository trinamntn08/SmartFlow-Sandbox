#include "workspaceInspectorPanel.h"
#include "../../flow/graphTypes.h"
#include "../workspaceState.h"
#include "displayText.h"
#include "hostSafe.h"
#include "layoutMetrics.h"
#include "widgetHelpers.h"
#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <smartflow/stepRegistry.h>
#include <smartflow/validation.h>
#include <QApplication>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>
#include <utility>

namespace smartflow
{
using widget_helpers::WrappingLabel;

// A selector that takes the width of the inspector instead of asking for that of its longest entry.
static HostSafe<QComboBox>* narrowChoice()
{
    auto choice{new HostSafe<QComboBox>};
    choice->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    return choice;
}

WorkspaceInspectorPanel::WorkspaceInspectorPanel(WorkspaceState& workspaceState, QWidget& workspaceWidget)
    : workspaceState(workspaceState), workspaceWidget(workspaceWidget)
{
}

QWidget& WorkspaceInspectorPanel::build()
{
    inspector = new QScrollArea;
    inspector->setFrameShape(QFrame::NoFrame);
    inspector->setWidgetResizable(true);
    inspector->setAccessibleName("Step inspector");
    return *inspector;
}

void WorkspaceInspectorPanel::commitFocusedParameter()
{
    ParameterForm::commitFocusedDraft(workspaceWidget);
}

bool WorkspaceInspectorPanel::hasFocusedDraft() const
{
    if (!parameterForm || !inspector)
        return false;
    const QWidget* body{inspector->widget()};
    const auto* field{qobject_cast<QLineEdit*>(QApplication::focusWidget())};
    return body && field && body->isAncestorOf(field) && field->isModified();
}

void WorkspaceInspectorPanel::discardDrafts()
{
    silence();
    inspectorGraph = {};
    focusAfterCommit.clear();
}

void WorkspaceInspectorPanel::silence()
{
    if (inspectorLive)
        *inspectorLive = false;
    parameterForm.reset();
}

void WorkspaceInspectorPanel::travelFromKeyboard(WorkspaceHistory::Direction direction)
{
    const bool back{direction == WorkspaceHistory::Direction::Undo};
    auto field{qobject_cast<QLineEdit*>(QApplication::focusWidget())};
    QWidget* body{inspector->widget()};
    if (field)
    {
        const bool local{back ? field->isUndoAvailable() : field->isRedoAvailable()};
        if (!body || !body->isAncestorOf(field) || field->isModified() || local)
        {
            if (back)
                field->undo();
            else
                field->redo();
            return;
        }
        focusAfterCommit = field->objectName();
    }
    const QPointer<QWidget> owner{&workspaceWidget};
    workspaceState.editing.travel(direction);
    if (owner)
        focusAfterCommit.clear();
}

void WorkspaceInspectorPanel::refreshInspector()
{
    const QString id{workspaceState.selectedNode()};
    Object graph{workspaceState.activeGraph()};
    Object node{findNode(graph, id)};
    if (inspectorGraph == graph && id == inspectorId)
        return;
    QString requestedFocus{std::exchange(focusAfterCommit, QString{})};
    if (inspectorId != id || inspectorGraph.value("id") != graph.value("id"))
        requestedFocus.clear();
    inspectorGraph = graph;
    inspectorId = id;
    reportLabel = nullptr;
    // Taking the body away ends the edit of a field in it. What was typed there belongs to the step
    // that was shown, so that body's callbacks are switched off first.
    silence();
    const auto live{std::make_shared<bool>(true)};
    inspectorLive = live;
    QWidget* old{inspector->takeWidget()};
    if (old)
    {
        old->hide();
        HostSafeControl::silenceAll(*old);
        old->deleteLater();
    }
    auto body{new QWidget};
    auto layout{new QVBoxLayout(body)};
    layout->setSpacing(metrics::controlSpacing);
    if (node.isEmpty())
    {
        layout->addWidget(widget_helpers::emptyState("Select a node to inspect it."));
        inspector->setWidget(body);
        return;
    }
    const std::optional<Step> step{stepOf(workspaceState.registry, node)};
    const std::optional<Method> method{methodOf(workspaceState.registry, node)};
    addHeading(*layout, node, step, method);
    addMethodChoice(*layout, node, live);
    if (method)
        addParameters(*layout, node, *method);
    outputNames.clear();
    if (step)
    {
        outputNames = portNames(step->outputs);
        addInputs(*layout, graph, id, step->inputs, live);
    }
    addReportAndRemoval(*layout, graph, id, live);
    layout->addStretch(); // aligning the layout to the top would cut texts that wrap into many lines
    inspector->setWidget(body);
    if (!requestedFocus.isEmpty())
    {
        QLineEdit* field{body->findChild<QLineEdit*>(requestedFocus)};
        if (field && field->isVisible())
            field->setFocus(Qt::OtherFocusReason);
    }
}

void WorkspaceInspectorPanel::addHeading(QVBoxLayout& layout, const Object& node, const std::optional<Step>& step,
                                         const std::optional<Method>& method)
{
    QString title{stepTitle(step, node)};
    if (method)
        title += " – " + method->title;
    auto heading{new WrappingLabel(title)};
    heading->setObjectName("inspectorTitle");
    widget_helpers::emphasize(*heading);
    layout.addWidget(heading);
    layout.addWidget(new WrappingLabel(node["id"].toString()));
}

void WorkspaceInspectorPanel::addMethodChoice(QVBoxLayout& layout, const Object& node,
                                              const std::shared_ptr<bool>& live)
{
    const Step* step{workspaceState.registry.step(node["stepType"].toObject())};
    if (!step)
        return;
    layout.addWidget(new QLabel("Method"));
    HostSafe<QComboBox>* box{narrowChoice()};
    box->setAccessibleName("Method");
    layout.addWidget(box);
    const Method* current{workspaceState.registry.method(step, node["algorithm"].toObject())};
    int selectedIndex{-1};
    for (const Method& method : step->methods)
    {
        if (&method == current)
            selectedIndex = box->count();
        box->addItem(method.title, ref(method.id, method.version));
    }
    box->setCurrentIndex(selectedIndex);
    connectMethodChoice(box, step, selectedIndex, node, live);
}

void WorkspaceInspectorPanel::addParameters(QVBoxLayout& layout, const Object& node, const Method& method)
{
    const QString id{node["id"].toString()};
    parameterForm = std::make_unique<ParameterForm>(
        layout, method.parameters, node["params"].toObject(), "param-", ParameterForm::Undo::ThenWorkspace,
        [this, node, id](QString name, QJsonValue value, bool keepFocus)
        {
            Object current{findNode(workspaceState.activeGraph(), id)};
            if (current != node)
                return;
            auto settings{current["params"].toObject()};
            settings[name] = value;
            current["params"] = settings;
            if (keepFocus)
                focusAfterCommit = "param-" + name;
            const QPointer<QWidget> owner{&workspaceWidget};
            workspaceState.editing.updateNode(current);
            if (owner)
                focusAfterCommit.clear();
        },
        &workspaceWidget);
}

void WorkspaceInspectorPanel::addInputs(QVBoxLayout& layout, const Object& graph, const QString& id,
                                        const QList<Port>& inputs, const std::shared_ptr<bool>& live)
{
    for (const Port& port : inputs)
    {
        layout.addWidget(new WrappingLabel("Input · " + port.name + "  (" + port.type + ")"));
        HostSafe<QComboBox>* choice{narrowChoice()};
        choice->setAccessibleName(port.name + " input");
        const Object to{endpoint(id, port.name)};
        choice->addItem("Disconnected", Object{});
        Object current;
        for (const QJsonValue& edgeValue : graph["edges"].toArray())
        {
            const auto edge{edgeValue.toObject()};
            if (detail::sameEndpoint(edge["to"].toObject(), to))
                current = edge["from"].toObject();
        }
        int selectedIndex{-1};
        for (const QJsonValue& nodeValue : graph["nodes"].toArray())
        {
            const auto candidate{nodeValue.toObject()};
            const Step source{stepOf(workspaceState.registry, candidate).value_or(Step{})};
            const QStringList names{portNames(source.outputs)};
            for (const QString& name : names)
            {
                const Object from{endpoint(candidate["id"].toString(), name)};
                if (wireIssue(graph, workspaceState.registry, from, to).isEmpty())
                {
                    if (detail::sameEndpoint(from, current))
                        selectedIndex = choice->count();
                    choice->addItem(from["node"].toString() + (names.size() > 1 ? " · " : ".") + name, from);
                }
            }
        }
        if (selectedIndex < 0 && !current.isEmpty())
        {
            selectedIndex = choice->count();
            choice->addItem("Unavailable · " + current["node"].toString(), current);
        }
        choice->setCurrentIndex(qMax(0, selectedIndex));
        layout.addWidget(choice);
        connectInputChoice(choice, to, live);
    }
}

void WorkspaceInspectorPanel::addReportAndRemoval(QVBoxLayout& layout, const Object& graph, const QString& id,
                                                  const std::shared_ptr<bool>& live)
{
    reportLabel = new WrappingLabel({});
    reportLabel->setObjectName("inspectorReport");
    layout.addWidget(reportLabel);
    auto remove{new QPushButton("Remove node")};
    remove->setEnabled(graph["nodes"].toArray().size() > 1);
    layout.addWidget(remove);
    connectNodeRemoval(remove, id, live);
}

void WorkspaceInspectorPanel::connectMethodChoice(HostSafe<QComboBox>* box, const Step* step, int selectedIndex,
                                                  const Object& node, const std::shared_ptr<bool>& live)
{
    box->onChange(&QComboBox::activated, workspaceWidget,
                  [this, box, step, selectedIndex, node, live](int index)
                  {
                      if (!*live || index < 0 || index >= step->methods.size() || index == selectedIndex)
                          return;
                      Object updatedNode{node};
                      updatedNode["algorithm"] = box->itemData(index).toJsonObject();
                      Object next{defaults(step->methods[index])};
                      auto prev{updatedNode["params"].toObject()};
                      for (const QString& name : next.keys())
                          if (prev.value(name).type() == next.value(name).type())
                              next[name] = prev[name];
                      updatedNode["params"] = next;
                      workspaceState.editing.updateNode(updatedNode);
                  });
}

void WorkspaceInspectorPanel::connectInputChoice(HostSafe<QComboBox>* choice, const Object& to,
                                                 const std::shared_ptr<bool>& live)
{
    choice->onChange(&QComboBox::activated, workspaceWidget,
                     [this, choice, to, live](int index)
                     {
                         if (*live)
                             workspaceState.editing.connectPorts(choice->itemData(index).toJsonObject(), to, {});
                     });
}

void WorkspaceInspectorPanel::connectNodeRemoval(QPushButton* remove, const QString& id,
                                                 const std::shared_ptr<bool>& live)
{
    QObject::connect(remove, &QPushButton::clicked, &workspaceWidget,
                     [this, id, live]
                     {
                         if (*live)
                             workspaceState.editing.removeNode(id);
                     });
}

void WorkspaceInspectorPanel::refreshSelectedRun()
{
    if (!reportLabel)
        return;
    const Object snapshot{workspaceState.execution.report()};
    const QString id{workspaceState.selectedNode()};
    const auto report{snapshot.value("nodes").toObject().value(id).toObject()};
    const auto ports{snapshot.value("values").toObject().value(id).toObject()};
    const auto outputs{snapshot.value("outputs").toObject()};
    QString text{report.value("status").toString("Run to inspect this node.")};
    if (ports.size() > 1)
        for (const QString& port : std::as_const(outputNames))
            text += "\n" + port + " · " + valueText(ports.value(port));
    else if (outputs.contains(id))
        text += " · " + valueText(outputs.value(id));
    if (report.contains("preview"))
        text += " · Preview " + valueText(report.value("preview"));
    if (report.contains("reason"))
        text += "\n" + report.value("reason").toString();
    reportLabel->setText(text);
}

} // namespace smartflow
