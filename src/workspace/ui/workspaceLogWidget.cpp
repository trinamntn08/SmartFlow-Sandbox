#include "workspaceLogWidget.h"
#include "../workspaceHelpers.h"
#include "../workspaceState.h"
#include "widgetHelpers.h"
#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QMetaObject>
#include <QPointer>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTableView>

namespace smartflow
{
using applog::Level;

WorkspaceLogWidget::WorkspaceLogWidget(WorkspaceState& state, QPushButton& toggle, QSplitter& split)
    : LogPanelWidget{state.log, {Level::Info, Level::Warning, Level::Error}, {"Run", "Step", "Workspace", "Recovery"}},
      state(state)
{
    setAccessibleName("Workspace log");
    run = new QComboBox;
    run->setObjectName("logRun");
    run->setAccessibleName("Log run");
    run->addItem("All runs");
    run->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    run->setMinimumContentsLength(16);
    addFilter(*run);
    selection = new QCheckBox("Selected node");
    selection->setObjectName("logSelection");
    selection->setAccessibleName("Selected node");
    selection->setToolTip("Show only entries for the selected node, including steps in a component");
    addFilter(*selection);
    table->setAccessibleDescription("In Build mode, press Enter to select the row's node.");
    table->setColumnWidth(3, widget_helpers::columnWidth(*table, "component.step"));

    split.addWidget(this);
    hide();
    connectControls(toggle);
}

void WorkspaceLogWidget::connectControls(QPushButton& toggle)
{
    connect(&toggle, &QPushButton::toggled, this,
            [this, &toggle](bool visible)
            {
                setVisible(visible);
                if (visible)
                    search->setFocus(Qt::ShortcutFocusReason);
                else
                    toggle.setFocus(Qt::ShortcutFocusReason);
            });
    connect(this, &LogPanelWidget::closeRequested, &toggle, &QPushButton::toggle);
    connect(run, &QComboBox::currentIndexChanged, this, &WorkspaceLogWidget::refreshWorkspaceFilter);
    connect(selection, &QCheckBox::toggled, this, &WorkspaceLogWidget::refreshWorkspaceFilter);
    connect(this, &LogPanelWidget::entryActivated, this, &WorkspaceLogWidget::activateNode);
}

void WorkspaceLogWidget::refreshChoices(const applog::LogModel& log)
{
    if (!isVisible() && log.rowCount())
        return;
    // One run follows another, so the newest and the oldest one tell whether the list is still right.
    const auto runOf{[&log](int row) { return log.eventAt(row).fields.value(log_fields::runKey).toString(); }};
    int newest{log.rowCount() - 1};
    while (newest >= 0 && (isAfterPause(log.eventAt(newest)) || runOf(newest).isEmpty()))
        --newest;
    int oldest{0};
    while (oldest < newest && runOf(oldest).isEmpty())
        ++oldest;
    if (newest >= 0 && run->itemData(1) == runOf(newest) && run->itemData(run->count() - 1) == runOf(oldest))
        return;

    const QVariant previous{run->currentData()};
    const QSignalBlocker quiet{run};
    // New runs arrive at the front. Remove only runs that fell out of history.
    int index{1};
    for (int i{newest}; i >= oldest; --i)
    {
        const QString id{runOf(i)};
        if (id.isEmpty() || run->itemData(index - 1) == id)
            continue;
        if (run->itemData(index) != id)
        {
            const QString time{log.eventAt(i).time.toLocalTime().toString("HH:mm:ss")};
            run->insertItem(index, time + " · " + id.left(8), id);
        }
        ++index;
    }
    while (run->count() > index)
        run->removeItem(run->count() - 1);
    if (run->currentData() != previous)
    {
        run->setCurrentIndex(0);
        refreshWorkspaceFilter();
    }
}

void WorkspaceLogWidget::refreshSelection()
{
    if (selection->isChecked())
        refreshWorkspaceFilter();
}

void WorkspaceLogWidget::refreshWorkspaceFilter()
{
    runId = QJsonValue::fromVariant(run->currentData());
    if (selection->isChecked())
        selected = state.selectedNode();
    refreshFilter();
}

bool WorkspaceLogWidget::accepts(const applog::Event& event) const
{
    if (!runId.isNull() && event.fields.value(log_fields::runKey) != runId)
        return false;
    return !selection->isChecked() || event.fields.value(log_fields::nodeKey) == selected ||
           event.fields.value(log_fields::instanceKey) == selected;
}

QString WorkspaceLogWidget::fieldsText(const applog::Event& event) const
{
    QString result;
    const auto add{[&](const QString& title, QLatin1StringView key)
                   {
                       const auto id{event.fields.value(key).toString()};
                       if (!id.isEmpty())
                           result += title + id;
                   }};
    add(" · Graph ", log_fields::graphKey);
    add(" · Node ", log_fields::nodeKey);
    add(" · Instance ", log_fields::instanceKey);
    add("\nRun ", log_fields::runKey);
    return result;
}

void WorkspaceLogWidget::showExportError(const QString& message)
{
    state.showIssue(message);
}

QString WorkspaceLogWidget::selectableNode(const LogEntry& item) const
{
    if (state.useMode())
        return {};
    const QString target{item.instanceId.isEmpty() ? item.nodeId : item.instanceId};
    const Object graph{state.activeGraph()};
    const Object node{findNode(graph, target)};
    if (item.graphId != graph.value("id").toString() || target.isEmpty() || node.isEmpty() ||
        (!item.instanceId.isEmpty() && !isInstance(node)) || !ambiguousNodeIssue(graph, {target}).isEmpty())
        return {};
    return target;
}

void WorkspaceLogWidget::activateNode(int row)
{
    const LogEntry item{state.log.entry(row)};
    if (selectableNode(item).isEmpty())
        return;
    // A direct selection receiver can close this workspace, and Qt still uses the table after a double-click.
    // The state goes away before this widget does.
    QMetaObject::invokeMethod(
        this,
        [this, item, alive = QPointer<WorkspaceState>{&state}]
        {
            if (!alive)
                return;
            const QString target{selectableNode(item)};
            if (!target.isEmpty())
                state.editing.requestSelection(target);
        },
        Qt::QueuedConnection);
}
} // namespace smartflow
