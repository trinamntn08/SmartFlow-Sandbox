#include "workspaceUsePanel.h"
#include "../../flow/execution/runStatus.h"
#include "../workspaceState.h"
#include "../workspaceView.h"
#include "displayText.h"
#include "hostSafe.h"
#include "layoutMetrics.h"
#include "widgetHelpers.h"
#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <smartflow/validation.h>
#include <smartflow/project.h>
#include <QComboBox>
#include <QFrame>
#include <QLabel>
#include <QScrollArea>
#include <QSignalBlocker>
#include <algorithm>

namespace smartflow
{
using widget_helpers::button;
using widget_helpers::column;
using widget_helpers::emphasize;

WorkspaceUsePanel::WorkspaceUsePanel(WorkspaceState& workspaceState, QWidget& workspaceWidget)
    : workspaceState(workspaceState), workspaceWidget(workspaceWidget)
{
}

void WorkspaceUsePanel::build(QHBoxLayout* middle)
{
    panel = new QFrame;
    panel->setObjectName("usePanel");
    panel->setAccessibleName("Use");
    panel->setMinimumWidth(300);
    panel->setFrameShape(QFrame::StyledPanel);
    panel->hide();
    QVBoxLayout* outer{column(panel)};
    QHBoxLayout* heading{widget_helpers::panelHeader(outer)};
    auto title{new QLabel("Use")};
    emphasize(*title);
    heading->addWidget(title, 1);
    empty = widget_helpers::emptyState("Use mode shows a component of this graph. Create or insert one in Build mode.");
    empty->setObjectName("useEmpty");
    empty->setMargin(metrics::pageMargin);
    outer->addWidget(empty, 1);
    // Everything of the tool is one page that scrolls when a component has many controls.
    bodyScroll = new QScrollArea;
    bodyScroll->setObjectName("useScroll");
    bodyScroll->setAccessibleName("Tool settings and result");
    bodyScroll->setFrameShape(QFrame::NoFrame);
    bodyScroll->setWidgetResizable(true);
    outer->addWidget(bodyScroll, 1);
    auto page{new QWidget};
    auto layout{new QVBoxLayout(page)};
    layout->setContentsMargins(metrics::pageMargin, metrics::pageMargin, metrics::pageMargin, metrics::pageMargin);
    layout->setSpacing(metrics::controlSpacing);
    buildToolSelector(layout);
    buildOutputSelector(layout);
    layout->addSpacing(metrics::sectionSpacing);
    buildResult(layout);
    layout->addSpacing(metrics::sectionSpacing);
    buildHistory(layout);
    layout->addStretch(); // aligning the layout to the top would cut texts that wrap into many lines
    bodyScroll->setWidget(page);
    middle->insertWidget(0, panel, 1);
    emphasize(*result);
    connectSelectors();
}

void WorkspaceUsePanel::buildToolSelector(QVBoxLayout* layout)
{
    layout->addWidget(new QLabel("Tool"));
    toolSelector = new HostSafe<QComboBox>;
    toolSelector->setObjectName("useTool");
    toolSelector->setAccessibleName("Tool");
    toolSelector->setToolTip("The component of this graph to use.");
    layout->addWidget(toolSelector);
    controls = new QWidget;
    controls->setObjectName("useControls");
    column(controls);
    layout->addWidget(controls);
}

void WorkspaceUsePanel::buildOutputSelector(QVBoxLayout* layout)
{
    layout->addWidget(new QLabel("Output"));
    outputSelector = new HostSafe<QComboBox>;
    outputSelector->setObjectName("useOutput");
    outputSelector->setAccessibleName("Output");
    outputSelector->setToolTip("The output of the component to show.");
    layout->addWidget(outputSelector);
}

void WorkspaceUsePanel::buildResult(QVBoxLayout* layout)
{
    layout->addWidget(new QLabel("Result"));
    result = widget_helpers::plainLabel({});
    result->setObjectName("useResult");
    result->setAccessibleName("Result");
    result->setWordWrap(true);
    result->setTextInteractionFlags(Qt::TextSelectableByMouse);
    result->setContentsMargins(0, metrics::controlSpacing, 0, metrics::controlSpacing);
    layout->addWidget(result);
    progress = widget_helpers::plainLabel({});
    progress->setObjectName("useProgress");
    progress->setAccessibleName("Run progress");
    progress->setWordWrap(true);
    layout->addWidget(progress);
    issueLabel = widget_helpers::issueLabel();
    issueLabel->setObjectName("useIssue");
    layout->addWidget(issueLabel);
}

void WorkspaceUsePanel::buildHistory(QVBoxLayout* layout)
{
    auto history{new QHBoxLayout};
    history->setSpacing(metrics::controlSpacing);
    layout->addLayout(history);
    undoButton = button(history, "Undo", [this] { workspaceState.editing.travel(WorkspaceHistory::Direction::Undo); });
    undoButton->setObjectName("useUndo");
    redoButton = button(history, "Redo", [this] { workspaceState.editing.travel(WorkspaceHistory::Direction::Redo); });
    redoButton->setObjectName("useRedo");
    history->addStretch();
}

void WorkspaceUsePanel::connectSelectors()
{
    toolSelector->onChange(&QComboBox::currentIndexChanged, workspaceWidget,
                           [this](int index)
                           {
                               if (index >= 0)
                                   workspaceState.editing.setUseTool(toolSelector->itemData(index).toString());
                           });
    outputSelector->onChange(&QComboBox::currentIndexChanged, workspaceWidget,
                             [this](int index)
                             {
                                 if (index >= 0)
                                     workspaceState.editing.setUseOutput(outputSelector->itemData(index).toString());
                             });
}

void WorkspaceUsePanel::discardDrafts()
{
    parameterForm.reset();
    shown.reset();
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

static bool sameControl(const Parameter& first, const Parameter& second)
{
    if (first.name != second.name || first.label != second.label || first.kind.index() != second.kind.index() ||
        defaultValue(first) != defaultValue(second))
        return false;
    const auto* range{std::get_if<Number>(&first.kind)};
    const auto* other{std::get_if<Number>(&second.kind)};
    return !range || !other || (range->min == other->min && range->max == other->max);
}

bool WorkspaceUsePanel::isShown(const ToolControls& wanted) const
{
    return shown && shown->tool == wanted.tool &&
           std::equal(shown->parameters.begin(), shown->parameters.end(), wanted.parameters.begin(),
                      wanted.parameters.end(), sameControl);
}

void WorkspaceUsePanel::refreshUse(const QStringList& issues)
{
    const bool on{workspaceState.useMode()};
    panel->setVisible(on);
    if (!on)
        return;
    const Object saved{workspace_view::useSettings(workspaceState.projectState.project())};
    const Object tool{refreshTools(saved.value("tool").toString())};
    refreshFields(tool);
    refreshOutputs(tool, saved.value("output").toString());
    refreshProblems(issues);
}

Object WorkspaceUsePanel::refreshTools(const QString& wanted)
{
    const Object graph{workspaceState.activeGraph()};
    QList<Object> tools;
    QStringList labels;
    QStringList ids;
    for (const QJsonValue& value : graph["nodes"].toArray())
    {
        const auto node{value.toObject()};
        if (!isInstance(node))
            continue;
        const QString title{stepTitle(stepOf(workspaceState.registry, node), node)};
        tools << node;
        ids << node["id"].toString();
        labels << title + " (" + ids.last() + ")";
    }
    choose(toolSelector, labels, ids, wanted);
    empty->setVisible(tools.isEmpty());
    bodyScroll->setVisible(!tools.isEmpty());
    return tools.value(toolSelector->currentIndex());
}

void WorkspaceUsePanel::refreshFields(const Object& tool)
{
    const Object params{tool["params"].toObject()};
    const ToolControls wanted{tool["id"].toString(),
                              methodOf(workspaceState.registry, tool).value_or(Method{}).parameters};
    if (!isShown(wanted))
        rebuildFields(wanted, params);
    else if (parameterForm)
        parameterForm->show(params);
}

void WorkspaceUsePanel::rebuildFields(const ToolControls& wanted, const Object& params)
{
    shown = wanted;
    // The controls of another tool. What was typed into the old ones belonged to that tool.
    parameterForm.reset();
    QWidget* old{controls->findChild<QWidget*>("useFields", Qt::FindDirectChildrenOnly)};
    if (old)
    {
        old->setObjectName({});
        old->hide();
        HostSafeControl::silenceAll(*old);
        old->deleteLater();
    }
    auto body{new QWidget};
    body->setObjectName("useFields");
    QVBoxLayout* fields{column(body)};
    fields->setSpacing(metrics::controlSpacing);
    fields->setContentsMargins(0, metrics::controlSpacing, 0, metrics::controlSpacing);
    controls->layout()->addWidget(body);
    QList<QWidget*> editors;
    if (!wanted.tool.isEmpty())
    {
        parameterForm = std::make_unique<ParameterForm>(
            *fields, wanted.parameters, params, "use-", ParameterForm::Undo::FieldOnly,
            [this, tool = wanted.tool](QString name, QJsonValue value, bool)
            {
                Object current{findNode(workspaceState.activeGraph(), tool)};
                if (!isInstance(current))
                    return;
                auto settings{current.value("params").toObject()};
                settings[name] = value;
                current["params"] = settings;
                workspaceState.editing.updateNode(current);
            },
            &workspaceWidget);
        editors = parameterForm->editors();
        if (editors.isEmpty())
            fields->addWidget(new QLabel("This component has no controls."));
    }
    orderTabStops(editors);
}

// Tab moves down the panel, although the controls were made after what follows them.
void WorkspaceUsePanel::orderTabStops(const QList<QWidget*>& editors)
{
    QWidget* before{toolSelector};
    for (QWidget* editor : editors)
    {
        QWidget::setTabOrder(before, editor);
        before = editor;
    }
    for (QWidget* after : QList<QWidget*>{outputSelector, undoButton, redoButton})
    {
        QWidget::setTabOrder(before, after);
        before = after;
    }
}

void WorkspaceUsePanel::refreshOutputs(const Object& tool, const QString& wanted)
{
    QStringList ports;
    QStringList portLabels;
    const Step step{stepOf(workspaceState.registry, tool).value_or(Step{})};
    for (const Port& port : step.outputs)
    {
        ports << port.name;
        portLabels << (port.type.isEmpty() ? port.name : port.name + " (" + port.type + ")");
    }
    choose(outputSelector, portLabels, ports, wanted);
}

void WorkspaceUsePanel::refreshProblems(const QStringList& issues)
{
    const QString full{issues.join('\n')};
    const QString problem{issues.isEmpty() ? QString{} : "This graph cannot run yet.\n"};
    issueLabel->setAccessibleDescription(problem + full);
    widget_helpers::showSummary(*issueLabel, problem + issueSummary(issues), full);
}

void WorkspaceUsePanel::refreshHistory(bool canUndo, bool canRedo)
{
    undoButton->setEnabled(canUndo);
    redoButton->setEnabled(canRedo);
}

// Why a run that has ended left the output without a value. Empty for any other run, also in an unknown phase.
static QString missingValueText(std::optional<detail::RunPhase> phase)
{
    if (!phase)
        return {};
    switch (*phase)
    {
    case detail::RunPhase::Running:
        break;
    case detail::RunPhase::Complete:
        return "The run produced no value for this output.";
    case detail::RunPhase::Failed:
        return "The run failed before this output was ready.";
    case detail::RunPhase::Cancelled:
        return "The run was cancelled before this output was ready.";
    }
    return {};
}

// The chosen output of the chosen tool in the displayed run.
void WorkspaceUsePanel::refreshProgress(const Object& snapshot)
{
    const auto tool{toolSelector->currentData().toString()};
    const auto output{outputSelector->currentData().toString()};
    const auto report{snapshot.value("nodes").toObject().value(tool).toObject()};
    const auto values{snapshot.value("values").toObject().value(tool).toObject()};
    const auto phase{snapshot.value("phase").toString()};
    QString text;
    bool problem{false};
    if (values.contains(output))
        text = valueText(values.value(output));
    else if (report.contains("reason"))
    {
        text = report.value("reason").toString();
        problem = true;
    }
    else if (workspaceState.execution.isRunning())
        // Instance previews use the exposed output IDs, just like their settled values.
        text = report.value("preview").toObject().contains(output)
                   ? "Preview " + valueText(report.value("preview").toObject().value(output))
                   : QString("Running…");
    else
    {
        text = missingValueText(detail::phaseFromText(phase));
        problem = !text.isEmpty();
        if (!problem)
            text = noRunText;
    }
    if (result->property("problem").toBool() != problem)
        result->setProperty("problem", problem);
    result->setText(text);
    const int total{snapshot.value("total").toInt()};
    const int completed{snapshot.value("completed").toInt()};
    const QString count{stepCount(completed, total)};
    progress->setText(workspaceState.execution.isCancelling()
                          ? (total > 0 ? count + " · cancelling" : QString("Cancelling…"))
                      : workspaceState.execution.isRunning() ? (total > 0 ? count + " · running" : QString("Starting…"))
                      : workspaceState.execution.isWaiting() ? QString(waitingText)
                      : phase.isEmpty()                      ? QString("Not run yet")
                                                             : count + " · " + phase);
}

} // namespace smartflow
