#include "gantt.h"
#include "../workspaceState.h"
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
        auto rect{option.rect.adjusted(4, 6, -4, -6)};
        auto duration{timing["duration"].toDouble(1)};
        auto x{[&](QString key) { return rect.left() + rect.width() * timing[key].toDouble() / duration; }};
        // A step still waiting for a thread has queued from readyMs until now.
        QString queued{timing.contains("startedMs") ? "startedMs" : timing["status"] == "ready" ? "duration" : ""};
        if (timing.contains("readyMs") && !queued.isEmpty())
            painter->fillRect(QRectF(x("readyMs"), rect.top(), qMax(1., x(queued) - x("readyMs")), rect.height()),
                              QColor("#e7ba75"));
        QString begin{timing.contains("startedMs") ? "startedMs" : "finishedMs"};
        if (timing.contains(begin))
            painter->fillRect(QRectF(x(begin), rect.top(), qMax(2., x("finishedMs") - x(begin)), rect.height()),
                              QColor("#83dce2"));
    }
};

WorkspaceGantt::WorkspaceGantt(WorkspaceState& workspaceState) : workspaceState(workspaceState) {}

void WorkspaceGantt::buildGantt()
{
    workspaceState.widgets.ganttPanel = new QWidget;
    auto layout{new QVBoxLayout(workspaceState.widgets.ganttPanel)};
    workspaceState.widgets.ganttEmpty = new QLabel("Run the graph to measure queue and execution time.");
    layout->addWidget(workspaceState.widgets.ganttEmpty);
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
            QObject::connect(button, &QPushButton::clicked, workspaceState.ui,
                             [=]
                             {
                                 workspaceState.widgets.timelineZoom =
                                     factor == 0 ? 1 : qBound(1., workspaceState.widgets.timelineZoom * factor, 8.);
                                 workspaceState.inspection.refreshRun();
                             });
        }};
    control("−", .5);
    control("+", 2);
    control("Fit run", 0);
    layout->addWidget(tools);
    workspaceState.widgets.gantt = new QTreeWidget;
    workspaceState.widgets.gantt->setObjectName("ganttRows");
    workspaceState.widgets.gantt->setRootIsDecorated(false);
    workspaceState.widgets.gantt->setHeaderLabels({"Step", "State", "Timeline", "Queue", "Run"});
    workspaceState.widgets.gantt->header()->setStretchLastSection(false);
    workspaceState.widgets.gantt->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    workspaceState.widgets.gantt->setItemDelegateForColumn(2, new TimelineDelegate(workspaceState.widgets.gantt));
    layout->addWidget(workspaceState.widgets.gantt, 1);
    workspaceState.widgets.contents["gantt"] = workspaceState.widgets.ganttPanel;
    // A row carries the node it selects: its own step, or the instance a component's step belongs to.
    QObject::connect(workspaceState.widgets.gantt, &QTreeWidget::itemClicked, workspaceState.ui,
                     [this](QTreeWidgetItem* item, int)
                     { workspaceState.editing.select(item->data(0, Qt::UserRole).toString()); });
    QObject::connect(workspaceState.widgets.gantt, &QTreeWidget::itemActivated, workspaceState.ui,
                     [this](QTreeWidgetItem* item, int)
                     { workspaceState.editing.select(item->data(0, Qt::UserRole).toString()); });
}

void WorkspaceGantt::refreshGantt()
{
    const auto reports{workspaceState.runState.report.value("nodes").toObject()};
    const auto scopes{workspaceState.runState.report.value("scopes").toObject()};
    const auto id{workspaceState.projectState.activeWorkspace["selection"].toString()};
    // Show the empty state until a run has produced step reports.
    workspaceState.widgets.gantt->setVisible(!reports.isEmpty());
    workspaceState.widgets.ganttPanel->findChild<QWidget*>("timelineTools")->setVisible(!reports.isEmpty());
    workspaceState.widgets.ganttEmpty->setAlignment(Qt::AlignTop);
    workspaceState.widgets.ganttEmpty->setVisible(reports.isEmpty());
    workspaceState.widgets.gantt->clear();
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
    for (auto nodeValue : workspaceState.ui->graph()["nodes"].toArray())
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
        for (auto bodyNode : node["component"].toObject().value("graph").toObject().value("nodes").toArray())
        {
            auto local{bodyNode.toObject().value("id").toString()};
            if (inner.contains(local))
                rows << Row{name + " / " + local, inner[local], name};
        }
    }
    const int first{scopes.isEmpty() ? 100 : 160}; // room for "instance / step"
    workspaceState.widgets.gantt->setColumnWidth(0, first);
    workspaceState.widgets.gantt->setColumnWidth(1, 96);
    workspaceState.widgets.gantt->setColumnWidth(
        2, qMax(110, workspaceState.widgets.gantt->viewport()->width() - 266 - first) *
               workspaceState.widgets.timelineZoom);
    workspaceState.widgets.gantt->setColumnWidth(3, 78);
    workspaceState.widgets.gantt->setColumnWidth(4, 82);
    for (const auto& row : rows)
    {
        auto name{row.label};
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
            workspaceState.widgets.gantt,
            {name, state, {}, elapsed("startedMs", "readyMs"), elapsed("finishedMs", "startedMs")})};
        // Why a step failed or was skipped: the last line of the reason. The inspector shows all of it.
        auto lines{report.value("reason").toString().split('\n', Qt::SkipEmptyParts)};
        if (!lines.isEmpty())
            for (int column{0}; column < workspaceState.widgets.gantt->columnCount(); ++column)
                item->setToolTip(column, Qt::convertFromPlainText(lines.last().trimmed(), Qt::WhiteSpaceNormal));
        report["duration"] = qMax(.001, workspaceState.runState.report["elapsedMs"].toDouble());
        if (!report.contains("finishedMs") && report.contains("startedMs"))
            report["finishedMs"] = report["duration"];
        item->setData(0, Qt::UserRole, row.node);
        item->setData(2, Qt::UserRole, report);
        item->setSelected(row.node == id);
    }
}
} // namespace smartflow
