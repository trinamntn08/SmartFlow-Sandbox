#include "gantt.h"
#include "../workspaceState.h"
#include "workspaceUi.h"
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

WorkspaceGantt::WorkspaceGantt(WorkspaceState& workspaceState, WorkspaceUi& workspaceUi)
    : workspaceState(workspaceState), workspaceUi(workspaceUi)
{
}

void WorkspaceGantt::buildGantt()
{
    workspaceUi.widgets.ganttPanel = new QWidget;
    auto layout{new QVBoxLayout(workspaceUi.widgets.ganttPanel)};
    workspaceUi.widgets.ganttEmpty = new QLabel("Run the graph to measure queue and execution time.");
    layout->addWidget(workspaceUi.widgets.ganttEmpty);
    auto tools{new QWidget};
    tools->setObjectName("timelineTools");
    auto row{new QHBoxLayout(tools)};
    row->setContentsMargins(0, 0, 0, 0);
    row->addWidget(new QLabel("Ready queue   /   Execution"));
    row->addStretch();
    auto control{
        [&](QString label, double factor)
        {
            auto button{new QPushButton(label)};
            row->addWidget(button);
            QObject::connect(button, &QPushButton::clicked, &workspaceUi.editor,
                             [=]
                             {
                                 timelineZoom = factor == 0 ? 1 : qBound(1., timelineZoom * factor, 8.);
                                 refreshLayout();
                             });
        }};
    control("−", .5);
    control("+", 2);
    control("Fit run", 0);
    layout->addWidget(tools);
    workspaceUi.widgets.gantt = new QTreeWidget;
    workspaceUi.widgets.gantt->setObjectName("ganttRows");
    workspaceUi.widgets.gantt->setRootIsDecorated(false);
    workspaceUi.widgets.gantt->setHeaderLabels({"Step", "State", "Timeline", "Queue", "Run"});
    workspaceUi.widgets.gantt->header()->setStretchLastSection(false);
    workspaceUi.widgets.gantt->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    workspaceUi.widgets.gantt->setItemDelegateForColumn(2, new TimelineDelegate(workspaceUi.widgets.gantt));
    layout->addWidget(workspaceUi.widgets.gantt, 1);
    workspaceUi.widgets.contents["gantt"] = workspaceUi.widgets.ganttPanel;
    // A row carries the node it selects: its own step, or the instance a component's step belongs to.
    QObject::connect(workspaceUi.widgets.gantt, &QTreeWidget::itemClicked, &workspaceUi.editor,
                     [this](QTreeWidgetItem* item, int)
                     { workspaceState.editing.select(item->data(0, Qt::UserRole).toString()); });
    QObject::connect(workspaceUi.widgets.gantt, &QTreeWidget::itemActivated, &workspaceUi.editor,
                     [this](QTreeWidgetItem* item, int)
                     { workspaceState.editing.select(item->data(0, Qt::UserRole).toString()); });
}

void WorkspaceGantt::refreshSelection()
{
    const QString selected{workspaceState.projectState.workspace().value("selection").toString()};
    QTreeWidget* gantt{workspaceUi.widgets.gantt};
    QTreeWidgetItem* firstMatch{nullptr};
    for (int index{0}; index < gantt->topLevelItemCount(); ++index)
    {
        QTreeWidgetItem* item{gantt->topLevelItem(index)};
        const bool match{item->data(0, Qt::UserRole).toString() == selected};
        item->setSelected(match);
        if (match && !firstMatch)
            firstMatch = item;
    }
    QTreeWidgetItem* current{gantt->currentItem()};
    if (!current || current->data(0, Qt::UserRole).toString() != selected)
        gantt->setCurrentItem(firstMatch, 0, QItemSelectionModel::NoUpdate);
}

void WorkspaceGantt::refreshLayout()
{
    QTreeWidget* gantt{workspaceUi.widgets.gantt};
    const int first{workspaceState.execution.report().value("scopes").toObject().isEmpty() ? 100 : 160};
    gantt->setColumnWidth(0, first);
    gantt->setColumnWidth(1, 96);
    gantt->setColumnWidth(2, qMax(110, gantt->viewport()->width() - 266 - first) * timelineZoom);
    gantt->setColumnWidth(3, 78);
    gantt->setColumnWidth(4, 82);
}

void WorkspaceGantt::refreshGantt()
{
    const Object snapshot{workspaceState.execution.report()};
    const auto reports{snapshot.value("nodes").toObject()};
    const auto scopes{snapshot.value("scopes").toObject()};
    // Show the empty state until a run has produced step reports.
    workspaceUi.widgets.gantt->setVisible(!reports.isEmpty());
    workspaceUi.widgets.ganttPanel->findChild<QWidget*>("timelineTools")->setVisible(!reports.isEmpty());
    workspaceUi.widgets.ganttEmpty->setAlignment(Qt::AlignTop);
    workspaceUi.widgets.ganttEmpty->setVisible(reports.isEmpty());
    workspaceUi.widgets.gantt->clear();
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
    for (const QJsonValue& nodeValue : workspaceState.graph()["nodes"].toArray())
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
            workspaceUi.widgets.gantt,
            {name, state, {}, elapsed("startedMs", "readyMs"), elapsed("finishedMs", "startedMs")})};
        // Why a step failed or was skipped: the last line of the reason. The inspector shows all of it.
        QStringList lines{report.value("reason").toString().split('\n', Qt::SkipEmptyParts)};
        if (!lines.isEmpty())
            for (int column{0}; column < workspaceUi.widgets.gantt->columnCount(); ++column)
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
