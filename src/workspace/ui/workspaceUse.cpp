#include "workspaceUse.h"
#include "../workspaceState.h"
#include "widgetHelpers.h"
#include <smartflow/workflowWorkspaceWidget.h>
#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <smartflow/validation.h>
#include <smartflow/project.h>
#include <QComboBox>
#include <QFrame>
#include <QLabel>
#include <QScrollArea>
#include <QSignalBlocker>

namespace smartflow
{
using widget_helpers::button;
using widget_helpers::column;
using widget_helpers::emphasize;

WorkspaceUse::WorkspaceUse(WorkspaceState& workspaceState, WorkflowWorkspaceWidget& workspaceWidget,
                           WorkspaceInspection& stepInspectorPanel)
    : workspaceState(workspaceState), workspaceWidget(workspaceWidget), stepInspectorPanel(stepInspectorPanel)
{
}

void WorkspaceUse::build(QHBoxLayout* middle)
{
    panel = new QFrame;
    panel->setObjectName("usePanel");
    panel->setAccessibleName("Use");
    panel->setMinimumWidth(300);
    panel->setFrameShape(QFrame::StyledPanel);
    panel->hide();
    QVBoxLayout* outer{column(panel)};
    auto top{new QWidget};
    top->setObjectName("panelHeader");
    auto heading{new QHBoxLayout(top)};
    heading->setContentsMargins(10, 7, 6, 7);
    auto title{new QLabel("Use")};
    emphasize(*title);
    heading->addWidget(title, 1);
    outer->addWidget(top);
    empty = new QLabel("Use mode shows a component of this graph. Create or insert one in Build mode.");
    empty->setObjectName("useEmpty");
    empty->setWordWrap(true);
    empty->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    empty->setMargin(14);
    outer->addWidget(empty, 1);
    // Everything of the tool is one page that scrolls when a component has many controls.
    bodyScroll = new QScrollArea;
    bodyScroll->setObjectName("useScroll");
    bodyScroll->setFrameShape(QFrame::NoFrame);
    bodyScroll->setWidgetResizable(true);
    outer->addWidget(bodyScroll, 1);
    auto page{new QWidget};
    auto layout{new QVBoxLayout(page)};
    layout->setContentsMargins(14, 12, 14, 12);
    layout->setSpacing(6);
    layout->setAlignment(Qt::AlignTop);
    layout->addWidget(new QLabel("Tool"));
    toolSelector = new QComboBox;
    toolSelector->setObjectName("useTool");
    toolSelector->setAccessibleName("Tool");
    toolSelector->setToolTip("The component of this graph to use.");
    layout->addWidget(toolSelector);
    controls = new QWidget;
    controls->setObjectName("useControls");
    column(controls);
    layout->addWidget(controls);
    layout->addWidget(new QLabel("Output"));
    outputSelector = new QComboBox;
    outputSelector->setObjectName("useOutput");
    outputSelector->setAccessibleName("Output");
    outputSelector->setToolTip("The output of the component to show.");
    layout->addWidget(outputSelector);
    layout->addSpacing(8);
    layout->addWidget(new QLabel("Result"));
    result = new QLabel;
    result->setObjectName("useResult");
    result->setAccessibleName("Result");
    result->setTextFormat(Qt::PlainText);
    result->setWordWrap(true);
    result->setTextInteractionFlags(Qt::TextSelectableByMouse);
    result->setContentsMargins(0, 6, 0, 6);
    layout->addWidget(result);
    progress = new QLabel;
    progress->setObjectName("useProgress");
    progress->setAccessibleName("Run progress");
    progress->setTextFormat(Qt::PlainText);
    layout->addWidget(progress);
    issueLabel = new QLabel;
    issueLabel->setObjectName("useIssue");
    issueLabel->setTextFormat(Qt::PlainText);
    issueLabel->setWordWrap(true);
    emphasize(*issueLabel);
    issueLabel->hide();
    layout->addWidget(issueLabel);
    layout->addSpacing(8);
    auto history{new QHBoxLayout};
    history->setSpacing(6);
    layout->addLayout(history);
    undoButton = button(history, "Undo", [this] { workspaceWidget.undo(); });
    undoButton->setObjectName("useUndo");
    redoButton = button(history, "Redo", [this] { workspaceWidget.redo(); });
    redoButton->setObjectName("useRedo");
    history->addStretch();
    bodyScroll->setWidget(page);
    middle->insertWidget(0, panel, 1);
    emphasize(*result);
    connectSelectors();
}

void WorkspaceUse::connectSelectors()
{
    QObject::connect(toolSelector, &QComboBox::currentIndexChanged, &workspaceWidget,
                     [this](int index)
                     {
                         if (index >= 0)
                             workspaceState.editing.setUse("tool", toolSelector->itemData(index).toString());
                     });
    QObject::connect(outputSelector, &QComboBox::currentIndexChanged, &workspaceWidget,
                     [this](int index)
                     {
                         if (index >= 0)
                             workspaceState.editing.setUse("output", outputSelector->itemData(index).toString());
                     });
}

void WorkspaceUse::discardDrafts()
{
    if (useLive)
        *useLive = false;
    useShown = {};
}

void WorkspaceUse::silence()
{
    discardDrafts();
    if (toolSelector)
        toolSelector->blockSignals(true);
    if (outputSelector)
        outputSelector->blockSignals(true);
}

// Fills a combo with labelled IDs when they changed and selects the wanted one, or the first.
static void choose(QComboBox* box, const QStringList& labels, const QStringList& ids, const QString& wanted)
{
    QSignalBlocker quiet{box};
    QStringList listed;
    QStringList held;
    for (int i{0}; i < box->count(); ++i)
    {
        listed << box->itemText(i);
        held << box->itemData(i).toString();
    }
    if (listed != labels || held != ids)
    {
        box->clear();
        for (int i{0}; i < ids.size(); ++i)
            box->addItem(labels[i], ids[i]);
    }
    box->setCurrentIndex(ids.isEmpty() ? -1 : qMax(0, int(ids.indexOf(wanted))));
}

void WorkspaceUse::refreshUse(const QString& issue)
{
    const bool on{workspaceState.useMode()};
    panel->setVisible(on);
    if (!on)
        return;
    const Object graph{workspaceState.activeGraph()};
    const Object saved{viewValue(workspaceState.projectState.project(), "use").toObject()};
    QList<Object> tools;
    QStringList labels;
    QStringList ids;
    for (const QJsonValue& value : graph["nodes"].toArray())
    {
        const auto node{value.toObject()};
        if (!isInstance(node))
            continue;
        auto title{stepTypeOf(workspaceState.registry, node).value("title").toString()};
        if (title.isEmpty())
            title = node["component"].toObject().value("title").toString("Component");
        tools << node;
        ids << node["id"].toString();
        labels << title + " (" + ids.last() + ")";
    }
    choose(toolSelector, labels, ids, saved.value("tool").toString());
    empty->setVisible(tools.isEmpty());
    bodyScroll->setVisible(!tools.isEmpty());
    const Object node{tools.value(toolSelector->currentIndex())};
    const QString tool{node["id"].toString()};
    const Object algorithm{algorithmOf(workspaceState.registry, node)};
    const Object params{node["params"].toObject()};
    const Object built{{"tool", tool}, {"parameters", algorithm["parameters"]}};
    if (built != useShown)
    {
        useShown = built;
        // The controls of another tool. What was typed into the old ones belonged to that tool.
        if (useLive)
            *useLive = false;
        std::shared_ptr<bool> live{useLive = std::make_shared<bool>(true)};
        useFields.clear();
        QWidget* old{controls->findChild<QWidget*>("useFields", Qt::FindDirectChildrenOnly)};
        if (old)
        {
            old->setObjectName({});
            old->hide();
            old->deleteLater();
        }
        auto body{new QWidget};
        body->setObjectName("useFields");
        QVBoxLayout* fields{column(body)};
        fields->setSpacing(6);
        fields->setContentsMargins(0, 6, 0, 8);
        controls->layout()->addWidget(body);
        if (!tool.isEmpty())
            useFields = stepInspectorPanel.buildFields(fields, algorithm, params, "use-", live,
                                                       [=](QString name, QJsonValue value, bool)
                                                       {
                                                           Object current{findNode(workspaceState.activeGraph(), tool)};
                                                           if (!isInstance(current))
                                                               return;
                                                           auto settings{current.value("params").toObject()};
                                                           settings[name] = value;
                                                           current["params"] = settings;
                                                           workspaceState.editing.updateNode(current);
                                                       });
        if (!tool.isEmpty() && useFields.isEmpty())
            fields->addWidget(new QLabel("This component has no controls."));
        // Tab moves down the panel, although the controls were made after what follows them.
        QWidget* before{toolSelector};
        for (const WorkspaceInspection::Field& field : useFields)
        {
            QWidget::setTabOrder(before, field.inputWidget);
            before = field.inputWidget;
        }
        for (QWidget* after : QList<QWidget*>{outputSelector, undoButton, redoButton})
        {
            QWidget::setTabOrder(before, after);
            before = after;
        }
    }
    else
        for (const WorkspaceInspection::Field& field : useFields)
            field.show(params.value(field.name));
    QStringList ports;
    QStringList portLabels;
    const Object schemas{outputsOf(stepTypeOf(workspaceState.registry, node))};
    for (const QJsonValue& value : node["component"].toObject().value("outputs").toArray())
    {
        auto id{value.toObject().value("id").toString()};
        if (!schemas.contains(id))
            continue;
        ports << id;
        portLabels << (schemas[id].isString() ? id + " (" + schemas[id].toString() + ")" : id);
    }
    choose(outputSelector, portLabels, ports, saved.value("output").toString());
    issueLabel->setText(issue.isEmpty() ? QString() : "This graph cannot run yet.\n" + issue);
    issueLabel->setVisible(!issue.isEmpty());
}

void WorkspaceUse::refreshHistory(bool canUndo, bool canRedo)
{
    undoButton->setEnabled(canUndo);
    redoButton->setEnabled(canRedo);
}

// The chosen output of the chosen tool in the displayed run.
void WorkspaceUse::refreshProgress(const Object& snapshot)
{
    const auto tool{toolSelector->currentData().toString()};
    const auto output{outputSelector->currentData().toString()};
    const auto report{snapshot.value("nodes").toObject().value(tool).toObject()};
    const auto values{snapshot.value("values").toObject().value(tool).toObject()};
    const auto phase{snapshot.value("phase").toString()};
    QString text;
    bool problem{false};
    if (values.contains(output))
        text = widget_helpers::displayValue(values.value(output));
    else if (report.contains("reason"))
    {
        text = report.value("reason").toString();
        problem = true;
    }
    else if (workspaceState.execution.isRunning())
        // Instance previews use the exposed output IDs, just like their settled values.
        text = report.value("preview").toObject().contains(output)
                   ? "Preview " + widget_helpers::displayValue(report.value("preview").toObject().value(output))
                   : QString("Running…");
    else if (phase == "cancelled" || phase == "failed" || phase == "complete")
    {
        text = phase == "cancelled" ? "The run was cancelled before this output was ready."
               : phase == "failed"  ? "The run failed before this output was ready."
                                    : "The run produced no value for this output.";
        problem = true;
    }
    else
        text = "Run the pipeline to view its output";
    if (result->property("problem").toBool() != problem)
        result->setProperty("problem", problem);
    result->setText(text);
    const int total{snapshot.value("total").toInt()};
    const int completed{snapshot.value("completed").toInt()};
    const QString count{QString("%1/%2 %3").arg(completed).arg(total).arg(total == 1 ? "step" : "steps")};
    progress->setText(workspaceState.execution.isCancelling()
                          ? (total > 0 ? count + " · cancelling" : QString("Cancelling…"))
                      : workspaceState.execution.isRunning() ? (total > 0 ? count + " · running" : QString("Starting…"))
                      : phase.isEmpty() ? QString("Not run yet")
                                        : count + " · " + phase);
}

} // namespace smartflow
