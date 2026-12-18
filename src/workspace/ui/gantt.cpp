#include "gantt.h"
#include "../workspaceState.h"
#include <smartflow/workflowWorkspaceWidget.h>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QStyledItemDelegate>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace smartflow
{
class TimelineDelegate final : public QStyledItemDelegate
{
  public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        QStyledItemDelegate::paint(painter, option, index);
        auto timing{index.data(Qt::UserRole).toJsonObject()};
        if (timing.isEmpty())
            return;
        QRect rect{option.rect.adjusted(4, 6, -4, -6)};
        auto duration{timing["duration"].toDouble(1)};
        auto x{[&](QString key) { return rect.left() + rect.width() * timing[key].toDouble() / duration; }};
        painter->fillRect(rect, option.palette.brush(QPalette::Base));
        const QColor spanColor{option.palette.color(QPalette::Text)};
        // A step still waiting for a thread has queued from readyMs until now.
        QString queued{timing.contains("startedMs") ? "startedMs" : timing["status"] == "ready" ? "duration" : ""};
        if (timing.contains("readyMs") && !queued.isEmpty())
            painter->fillRect(QRectF(x("readyMs"), rect.top(), qMax(1., x(queued) - x("readyMs")), rect.height()),
                              QBrush(spanColor, Qt::Dense4Pattern));
        QString begin{timing.contains("startedMs") ? "startedMs" : "finishedMs"};
        if (timing.contains(begin))
            painter->fillRect(QRectF(x(begin), rect.top(), qMax(2., x("finishedMs") - x(begin)), rect.height()),
                              spanColor);
    }
};

WorkspaceGantt::WorkspaceGantt(WorkspaceState& workspaceState, WorkflowWorkspaceWidget& workspaceWidget)
    : workspaceState(workspaceState), workspaceWidget(workspaceWidget)
{
}

QWidget& WorkspaceGantt::build()
{
    auto panel{new QWidget};
    auto layout{new QVBoxLayout(panel)};
    empty = new QLabel("Run the graph to measure queue and execution time.");
    layout->addWidget(empty);
    tools = new QWidget;
    tools->setObjectName("timelineTools");
    auto row{new QHBoxLayout(tools)};
    row->setContentsMargins(0, 0, 0, 0);
    row->addWidget(new QLabel("Ready queue   /   Execution"));
    row->addStretch();
    auto control{[&](QString label, double factor)
                 {
                     auto button{new QPushButton(label)};
                     row->addWidget(button);
                     connectZoomButton(button, factor);
                 }};
    control("−", .5);
    control("+", 2);
    control("Fit run", 0);
    layout->addWidget(tools);
    tree = new QTreeWidget;
    tree->setObjectName("ganttRows");
    tree->setRootIsDecorated(false);
    tree->setHeaderLabels({"Step", "State", "Timeline", "Queue", "Run"});
    tree->header()->setStretchLastSection(false);
    tree->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    tree->setItemDelegateForColumn(2, new TimelineDelegate(tree));
    layout->addWidget(tree, 1);
    connectRowSelection();
    return *panel;
}

void WorkspaceGantt::connectZoomButton(QPushButton* button, double factor)
{
    QObject::connect(button, &QPushButton::clicked, &workspaceWidget,
                     [this, factor]
                     {
                         timelineZoom = factor == 0 ? 1 : qBound(1., timelineZoom * factor, 8.);
                         refreshLayout();
                     });
}

void WorkspaceGantt::connectRowSelection()
{
    // A row carries the node it selects: its own step, or the instance a component's step belongs to.
    const auto selectRow{[this](QTreeWidgetItem* item, int)
                         { workspaceState.editing.select(item->data(0, Qt::UserRole).toString()); }};
    QObject::connect(tree, &QTreeWidget::itemClicked, &workspaceWidget, selectRow);
    QObject::connect(tree, &QTreeWidget::itemActivated, &workspaceWidget, selectRow);
}

void WorkspaceGantt::refreshSelection()
{
    const QString selected{workspaceState.projectState.workspace().value("selection").toString()};
    QTreeWidgetItem* firstMatch{nullptr};
    for (int index{0}; index < tree->topLevelItemCount(); ++index)
    {
        QTreeWidgetItem* item{tree->topLevelItem(index)};
        const bool match{item->data(0, Qt::UserRole).toString() == selected};
        item->setSelected(match);
        if (match && !firstMatch)
            firstMatch = item;
    }
    QTreeWidgetItem* current{tree->currentItem()};
    if (!current || current->data(0, Qt::UserRole).toString() != selected)
        tree->setCurrentItem(firstMatch, 0, QItemSelectionModel::NoUpdate);
}

void WorkspaceGantt::refreshLayout()
{
    const int first{workspaceState.execution.report().value("scopes").toObject().isEmpty() ? 100 : 160};
    tree->setColumnWidth(0, first);
    tree->setColumnWidth(1, 96);
    tree->setColumnWidth(2, qMax(110, tree->viewport()->width() - 266 - first) * timelineZoom);
    tree->setColumnWidth(3, 78);
    tree->setColumnWidth(4, 82);
}

void WorkspaceGantt::refreshGantt()
{
    const Object snapshot{workspaceState.execution.report()};
    const auto reports{snapshot.value("nodes").toObject()};
    const auto scopes{snapshot.value("scopes").toObject()};
    // Show the empty state until a run has produced step reports.
    tree->setVisible(!reports.isEmpty());
    tools->setVisible(!reports.isEmpty());
    empty->setAlignment(Qt::AlignTop);
    empty->setVisible(reports.isEmpty());
    tree->clear();
    if (reports.isEmpty())
        return;

    // One row per step in graph order. An instance has a row for each of its steps, in the order of
    // its definition, instead of one for itself.
    struct Row
    {
        QString label;
        QString step;
        QString node;
    };

    QList<Row> rows;
    for (const QJsonValue& nodeValue : workspaceState.activeGraph()["nodes"].toArray())
    {
        const auto node{nodeValue.toObject()};
        auto name{node["id"].toString()};
        QMap<QString, QString> inner; // body node -> step ID
        for (auto i{scopes.begin()}; i != scopes.end(); ++i)
            if (i.value().toObject().value("instance") == name)
                inner[i.value().toObject().value("node").toString()] = i.key();
        if (inner.isEmpty())
        {
            rows << Row{name, name, name};
            continue;
        }
        for (const QJsonValue& bodyNode :
             node["component"].toObject().value("graph").toObject().value("nodes").toArray())
        {
            auto local{bodyNode.toObject().value("id").toString()};
            if (inner.contains(local))
                rows << Row{name + " / " + local, inner[local], name};
        }
    }
    refreshLayout();
    for (const Row& row : rows)
    {
        QString name{row.label};
        auto report{reports[row.step].toObject()};
        auto elapsed{[&](QString end, QString begin)
                     {
                         return report.contains(end) && report.contains(begin)
                                    ? QString::number(report[end].toDouble() - report[begin].toDouble(), 'f', 2) + " ms"
                                    : QString("—");
                     }};
        auto state{report.value("status").toString()};
        double fraction{report.value("fraction").toDouble()};
        if (state == "running" && fraction > 0)
            state += QString(" %1%").arg(qRound(fraction * 100));
        auto item{new QTreeWidgetItem(
            tree, {name, state, {}, elapsed("startedMs", "readyMs"), elapsed("finishedMs", "startedMs")})};
        // Why a step failed or was skipped: the last line of the reason. The inspector shows all of it.
        QStringList lines{report.value("reason").toString().split('\n', Qt::SkipEmptyParts)};
        if (!lines.isEmpty())
            for (int column{0}; column < tree->columnCount(); ++column)
                item->setToolTip(column, Qt::convertFromPlainText(lines.last().trimmed(), Qt::WhiteSpaceNormal));
        report["duration"] = qMax(.001, snapshot["elapsedMs"].toDouble());
        if (!report.contains("finishedMs") && report.contains("startedMs"))
            report["finishedMs"] = report["duration"];
        item->setData(0, Qt::UserRole, row.node);
        item->setData(2, Qt::UserRole, report);
    }
    refreshSelection();
}
} // namespace smartflow
