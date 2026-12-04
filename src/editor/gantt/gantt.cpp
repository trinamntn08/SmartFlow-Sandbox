#include "gantt.h"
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

    void paint(QPainter* p, const QStyleOptionViewItem& opt, const QModelIndex& idx) const override
    {
        QStyledItemDelegate::paint(p, opt, idx);
        auto m = idx.data(Qt::UserRole).toJsonObject();
        if (m.isEmpty())
            return;
        auto rect = opt.rect.adjusted(4, 6, -4, -6);
        auto duration = m["duration"].toDouble(1);
        auto x = [&](QString key) { return rect.left() + rect.width() * m[key].toDouble() / duration; };
        // A step still waiting for a thread has queued from readyMs until now.
        QString queued = m.contains("startedMs") ? "startedMs" : m["status"] == "ready" ? "duration" : "";
        if (m.contains("readyMs") && !queued.isEmpty())
            p->fillRect(QRectF(x("readyMs"), rect.top(), qMax(1., x(queued) - x("readyMs")), rect.height()),
                        QColor("#e7ba75"));
        QString begin = m.contains("startedMs") ? "startedMs" : "finishedMs";
        if (m.contains(begin))
            p->fillRect(QRectF(x(begin), rect.top(), qMax(2., x("finishedMs") - x(begin)), rect.height()),
                        QColor("#83dce2"));
    }
};

void Editor::State::buildGantt()
{
    ganttPanel = new QWidget;
    auto layout = new QVBoxLayout(ganttPanel);
    ganttEmpty = new QLabel("Run the graph to measure queue and execution time.");
    layout->addWidget(ganttEmpty);
    auto tools = new QWidget;
    tools->setObjectName("timelineTools");
    auto row = new QHBoxLayout(tools);
    row->setContentsMargins(0, 0, 0, 0);
    row->addWidget(new QLabel("Ready queue   /   Execution"));
    row->addStretch();
    auto control = [&](QString label, double factor)
    {
        auto b = new QPushButton(label);
        row->addWidget(b);
        QObject::connect(b, &QPushButton::clicked, ui,
                         [=]
                         {
                             timelineZoom = factor == 0 ? 1 : qBound(1., timelineZoom * factor, 8.);
                             refreshRun();
                         });
    };
    control("−", .5);
    control("+", 2);
    control("Fit run", 0);
    layout->addWidget(tools);
    gantt = new QTreeWidget;
    gantt->setObjectName("ganttRows");
    gantt->setRootIsDecorated(false);
    gantt->setHeaderLabels({"Step", "State", "Timeline", "Queue", "Run"});
    gantt->header()->setStretchLastSection(false);
    gantt->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    gantt->setItemDelegateForColumn(2, new TimelineDelegate(gantt));
    layout->addWidget(gantt, 1);
    contents["gantt"] = ganttPanel;
    // A row carries the node it selects: its own step, or the instance a component's step belongs to.
    QObject::connect(gantt, &QTreeWidget::itemClicked, ui,
                     [this](QTreeWidgetItem* item, int) { select(item->data(0, Qt::UserRole).toString()); });
    QObject::connect(gantt, &QTreeWidget::itemActivated, ui,
                     [this](QTreeWidgetItem* item, int) { select(item->data(0, Qt::UserRole).toString()); });
}

void Editor::State::refreshGantt()
{
    const auto reports = run.value("nodes").toObject(), scopes = run.value("scopes").toObject();
    const auto id = doc["selection"].toString();
    gantt->setVisible(!reports.isEmpty());
    ganttPanel->findChild<QWidget*>("timelineTools")->setVisible(!reports.isEmpty());
    ganttEmpty->setAlignment(Qt::AlignTop);
    ganttEmpty->setVisible(reports.isEmpty());
    gantt->clear();
    if (reports.isEmpty())
        return;

    // One row per step in graph order. An instance has a row for each of its steps, in the order of
    // its definition, instead of one for itself.
    struct Row
    {
        QString label, step, node;
    };

    QList<Row> rows;
    for (auto v : ui->graph()["nodes"].toArray())
    {
        const auto node = v.toObject();
        auto name = node["id"].toString();
        QMap<QString, QString> inner; // body node -> step ID
        for (auto i = scopes.begin(); i != scopes.end(); ++i)
            if (i.value().toObject().value("instance") == name)
                inner[i.value().toObject().value("node").toString()] = i.key();
        if (inner.isEmpty())
        {
            rows << Row{name, name, name};
            continue;
        }
        for (auto b : node["component"].toObject().value("graph").toObject().value("nodes").toArray())
        {
            auto local = b.toObject().value("id").toString();
            if (inner.contains(local))
                rows << Row{name + " / " + local, inner[local], name};
        }
    }
    const int first = scopes.isEmpty() ? 100 : 160; // room for "instance / step"
    gantt->setColumnWidth(0, first);
    gantt->setColumnWidth(1, 96);
    gantt->setColumnWidth(2, qMax(110, gantt->viewport()->width() - 266 - first) * timelineZoom);
    gantt->setColumnWidth(3, 78);
    gantt->setColumnWidth(4, 82);
    for (const auto& row : rows)
    {
        auto name = row.label;
        auto r = reports[row.step].toObject();
        auto elapsed = [&](QString end, QString begin)
        {
            return r.contains(end) && r.contains(begin)
                       ? QString::number(r[end].toDouble() - r[begin].toDouble(), 'f', 2) + " ms"
                       : QString("—");
        };
        auto state = r.value("status").toString();
        double fraction = r.value("fraction").toDouble();
        if (state == "running" && fraction > 0)
            state += QString(" %1%").arg(qRound(fraction * 100));
        auto item = new QTreeWidgetItem(
            gantt, {name, state, {}, elapsed("startedMs", "readyMs"), elapsed("finishedMs", "startedMs")});
        // Why a step failed or was skipped: the last line of the reason. The inspector shows all of it.
        auto lines = r.value("reason").toString().split('\n', Qt::SkipEmptyParts);
        if (!lines.isEmpty())
            for (int column = 0; column < gantt->columnCount(); ++column)
                item->setToolTip(column, Qt::convertFromPlainText(lines.last().trimmed(), Qt::WhiteSpaceNormal));
        r["duration"] = qMax(.001, run["elapsedMs"].toDouble());
        if (!r.contains("finishedMs") && r.contains("startedMs"))
            r["finishedMs"] = r["duration"];
        item->setData(0, Qt::UserRole, row.node);
        item->setData(2, Qt::UserRole, r);
        item->setSelected(row.node == id);
    }
}
} // namespace smartflow
