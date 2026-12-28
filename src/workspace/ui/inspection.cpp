#include "inspection.h"
#include "../../flow/graphTypes.h"
#include "../workspaceState.h"
#include "displayText.h"
#include "widgetHelpers.h"
#include <smartflow/workflowWorkspaceWidget.h>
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
WorkspaceInspection::WorkspaceInspection(WorkspaceState& workspaceState, WorkflowWorkspaceWidget& workspaceWidget)
    : workspaceState(workspaceState), workspaceWidget(workspaceWidget)
{
}

QWidget& WorkspaceInspection::build()
{
    inspector = new QScrollArea;
    inspector->setFrameShape(QFrame::NoFrame);
    inspector->setWidgetResizable(true);
    return *inspector;
}

void WorkspaceInspection::commitFocusedParameter()
{
    ParameterForm::commitFocusedDraft(workspaceWidget);
}

bool WorkspaceInspection::hasFocusedDraft() const
{
    if (!parameterForm || !inspector)
        return false;
    const QWidget* body{inspector->widget()};
    const auto* field{qobject_cast<QLineEdit*>(QApplication::focusWidget())};
    return body && field && body->isAncestorOf(field) && field->isModified();
}

void WorkspaceInspection::discardDrafts()
{
    silence();
    inspectorGraph = {};
    focusAfterCommit.clear();
}

void WorkspaceInspection::silence()
{
    if (inspectorLive)
        *inspectorLive = false;
    parameterForm.reset();
}

void WorkspaceInspection::travelFromKeyboard(bool back)
{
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
    const QPointer<WorkflowWorkspaceWidget> owner{&workspaceWidget};
    workspaceState.editing.travel(back ? WorkspaceHistory::Direction::Undo : WorkspaceHistory::Direction::Redo);
    if (owner)
        focusAfterCommit.clear();
}

void WorkspaceInspection::refreshInspector()
{
    auto id{workspaceState.projectState.workspace()["selection"].toString()};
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
        old->deleteLater();
    }
    auto body{new QWidget};
    auto layout{new QVBoxLayout(body)};
    layout->setAlignment(Qt::AlignTop);
    layout->setSpacing(6);
    if (node.isEmpty())
    {
        layout->addWidget(new QLabel("Select a step to inspect it."));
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
    inspector->setWidget(body);
    if (!requestedFocus.isEmpty())
    {
        QLineEdit* field{body->findChild<QLineEdit*>(requestedFocus)};
        if (field && field->isVisible())
            field->setFocus(Qt::OtherFocusReason);
    }
}

void WorkspaceInspection::addHeading(QVBoxLayout& layout, const Object& node, const std::optional<Step>& step,
                                     const std::optional<Method>& method)
{
    auto heading{new QLabel};
    heading->setTextFormat(Qt::PlainText);
    heading->setObjectName("inspectorTitle");
    QString title{stepTitle(step, node)};
    if (method)
        title += " – " + method->title;
    heading->setText(title);
    widget_helpers::emphasize(*heading);
    layout.addWidget(heading);
    layout.addWidget(widget_helpers::plainLabel(node["id"].toString()));
}

void WorkspaceInspection::addMethodChoice(QVBoxLayout& layout, const Object& node, const std::shared_ptr<bool>& live)
{
    const Step* step{workspaceState.registry.step(node["stepType"].toObject())};
    if (!step)
        return;
    layout.addWidget(new QLabel("Method"));
    auto box{new QComboBox};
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

void WorkspaceInspection::addParameters(QVBoxLayout& layout, const Object& node, const Method& method)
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
            const QPointer<WorkflowWorkspaceWidget> owner{&workspaceWidget};
            workspaceState.editing.updateNode(current);
            if (owner)
                focusAfterCommit.clear();
        },
        &workspaceWidget);
}

void WorkspaceInspection::addInputs(QVBoxLayout& layout, const Object& graph, const QString& id,
                                    const QList<Port>& inputs, const std::shared_ptr<bool>& live)
{
    for (const Port& port : inputs)
    {
        layout.addWidget(widget_helpers::plainLabel("Input · " + port.name + "  (" + port.type + ")"));
        auto choice{new QComboBox};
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

void WorkspaceInspection::addReportAndRemoval(QVBoxLayout& layout, const Object& graph, const QString& id,
                                              const std::shared_ptr<bool>& live)
{
    reportLabel = new QLabel;
    reportLabel->setObjectName("inspectorReport");
    reportLabel->setTextFormat(Qt::PlainText);
    reportLabel->setWordWrap(true);
    layout.addWidget(reportLabel);
    auto remove{new QPushButton("Remove node")};
    remove->setEnabled(graph["nodes"].toArray().size() > 1);
    layout.addWidget(remove);
    connectNodeRemoval(remove, id, live);
}

void WorkspaceInspection::connectMethodChoice(QComboBox* box, const Step* step, int selectedIndex, const Object& node,
                                              const std::shared_ptr<bool>& live)
{
    QObject::connect(box, &QComboBox::activated, &workspaceWidget,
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

void WorkspaceInspection::connectInputChoice(QComboBox* choice, const Object& to, const std::shared_ptr<bool>& live)
{
    QObject::connect(choice, &QComboBox::activated, &workspaceWidget,
                     [this, choice, to, live](int index)
                     {
                         if (*live)
                             workspaceState.editing.connectPorts(choice->itemData(index).toJsonObject(), to, {});
                     });
}

void WorkspaceInspection::connectNodeRemoval(QPushButton* remove, const QString& id, const std::shared_ptr<bool>& live)
{
    QObject::connect(remove, &QPushButton::clicked, &workspaceWidget,
                     [this, id, live]
                     {
                         if (*live)
                             workspaceState.editing.erase(id);
                     });
}

void WorkspaceInspection::refreshSelectedRun()
{
    if (!reportLabel)
        return;
    const Object snapshot{workspaceState.execution.report()};
    const QString id{workspaceState.projectState.workspace().value("selection").toString()};
    const auto report{snapshot.value("nodes").toObject().value(id).toObject()};
    const auto ports{snapshot.value("values").toObject().value(id).toObject()};
    const auto outputs{snapshot.value("outputs").toObject()};
    QString text{report.value("status").toString("Run to inspect this step.")};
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
