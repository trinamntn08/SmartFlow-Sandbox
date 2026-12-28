#include "workspaceGanttPanel.h"
#include "../../flow/execution/runStatus.h"
#include "../workspaceState.h"
#include "hostSafe.h"
#include "widgetHelpers.h"
#include <smartflow/component.h>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QMap>
#include <QPointer>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QStyledItemDelegate>
#include <QTextDocument>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <array>

namespace smartflow
{
/// @brief Keeps the columns as wide as their text and gives the bars the rest of the viewport.
class GanttTree : public QTreeWidget
{
  public:
    void replaceRows(qsizetype count)
    {
        clear();
        textWidths = {};
        // Room for what most runs come to show, so that the columns stay where they are meanwhile.
        const int time{widget_helpers::columnWidth(*this, "0000.00 ms")};
        usualWidths = {0, widget_helpers::columnWidth(*this, "running 100%"), 0, time, time};
        for (qsizetype row{0}; row < count; ++row)
            addTopLevelItem(new QTreeWidgetItem);
    }

    void setTimelineZoom(double factor)
    {
        zoom = factor;
        fitColumns();
    }

  protected:
    // Measures a text when it changes. Progress can widen a column but not make it narrower again.
    void dataChanged(const QModelIndex& first, const QModelIndex& last, const QList<int>& roles) override
    {
        QTreeWidget::dataChanged(first, last, roles);
        if (!roles.contains(Qt::DisplayRole))
            return;
        const int width{widget_helpers::columnWidth(*this, first.data().toString())};
        int& widest{textWidths[first.column()]};
        if (width <= widest)
            return;
        widest = width;
        fitColumns();
    }

    bool viewportEvent(QEvent* event) override
    {
        if (event->type() == QEvent::Resize)
        {
            const auto resize{static_cast<QResizeEvent*>(event)};
            if (resize->size().width() != resize->oldSize().width() && !fitQueued)
            {
                fitQueued = true;
                QMetaObject::invokeMethod(
                    this,
                    [this]
                    {
                        fitQueued = false;
                        fitColumns();
                    },
                    Qt::QueuedConnection);
            }
        }
        return QTreeWidget::viewportEvent(event);
    }

  private:
    void fitColumns()
    {
        // Longer names would push the bars out of the panel.
        const int letter{fontMetrics().averageCharWidth()};
        const int longestName{qMax(18 * letter, viewport()->width() / 4)};
        const std::array<int, 5> wanted{qMin(textWidths[0], longestName), usualWidths[1], 110, usualWidths[3],
                                        usualWidths[4]};
        // Only a name can be cut, and its first letters stay.
        std::array<int, 5> least{textWidths};
        least[0] = qMin(textWidths[0], 8 * letter);
        std::array<int, 5> widths{};
        int missing{-viewport()->width()};
        for (int column{0}; column < columnCount(); ++column)
        {
            least[column] = qMax(least[column], header()->sectionSizeHint(column));
            widths[column] = qMax(least[column], wanted[column]);
            missing += widths[column];
        }
        // In a narrow panel the bars give way first, then the room that no text needs yet, then a long name.
        // The state changes most often during a run, so it is the last one to lose that room.
        for (int column : {2, 3, 4, 1, 0})
        {
            const int given{qBound(0, missing, widths[column] - least[column])};
            widths[column] -= given;
            missing -= given;
        }
        widths[2] = qRound((widths[2] + qMax(0, -missing)) * zoom);
        for (int column{0}; column < columnCount(); ++column)
            setColumnWidth(column, widths[column]);
    }

    std::array<int, 5> textWidths{};  // the widest text so far in each column
    std::array<int, 5> usualWidths{}; // the widest text that a run usually comes to show
    double zoom{1};
    bool fitQueued{false};
};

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
        const bool ready{detail::statusFromText(timing["status"].toString()) == detail::StepStatus::Ready};
        QString queued{timing.contains("startedMs") ? "startedMs" : ready ? "duration" : ""};
        if (timing.contains("readyMs") && !queued.isEmpty())
            painter->fillRect(QRectF(x("readyMs"), rect.top(), qMax(1., x(queued) - x("readyMs")), rect.height()),
                              QBrush(spanColor, Qt::Dense4Pattern));
        QString begin{timing.contains("startedMs") ? "startedMs" : "finishedMs"};
        if (timing.contains(begin))
            painter->fillRect(QRectF(x(begin), rect.top(), qMax(2., x("finishedMs") - x(begin)), rect.height()),
                              spanColor);
    }
};

QList<GanttRow> ganttRows(const Object& graph, const Object& scopes)
{
    QList<GanttRow> rows;
    for (const QJsonValue& nodeValue : graph["nodes"].toArray())
    {
        const auto node{nodeValue.toObject()};
        auto name{node["id"].toString()};
        QMap<QString, QString> inner; // body node -> step ID
        for (auto i{scopes.begin()}; i != scopes.end(); ++i)
            if (i.value().toObject().value("instance") == name)
                inner[i.value().toObject().value("node").toString()] = i.key();
        if (inner.isEmpty())
        {
            rows << GanttRow{name, name, name};
            continue;
        }
        for (const QJsonValue& bodyNode : componentSteps(node))
        {
            auto local{bodyNode.toObject().value("id").toString()};
            if (inner.contains(local))
                rows << GanttRow{name + " / " + local, inner[local], name};
        }
    }
    return rows;
}

void showRow(QTreeWidgetItem& item, const GanttRow& row, const Object& report, double elapsedMs)
{
    auto between{[&](QString begin, QString end)
                 {
                     return report.contains(end) && report.contains(begin)
                                ? QString::number(report[end].toDouble() - report[begin].toDouble(), 'f', 2) + " ms"
                                : QString("—");
                 }};
    auto state{report.value("status").toString()};
    const double fraction{report.value("fraction").toDouble()};
    if (detail::statusFromText(state) == detail::StepStatus::Running && fraction > 0)
        state += QString(" %1%").arg(qRound(fraction * 100));
    const QStringList texts{row.label, state, {}, between("readyMs", "startedMs"), between("startedMs", "finishedMs")};
    // Why a step failed or was skipped: the last line of the reason. The inspector shows all of it.
    const QStringList lines{report.value("reason").toString().split('\n', Qt::SkipEmptyParts)};
    const QString reason{lines.isEmpty() ? QString{} : lines.last().trimmed()};
    for (int column{0}; column < texts.size(); ++column)
    {
        QString hint{reason};
        if (column == 0) // the column can be too narrow for the name
            hint = reason.isEmpty() ? row.label : row.label + '\n' + reason;
        item.setText(column, texts[column]);
        item.setToolTip(column, hint.isEmpty() ? QString{} : Qt::convertFromPlainText(hint, Qt::WhiteSpaceNormal));
    }
    Object timing{report};
    timing["duration"] = qMax(.001, elapsedMs);
    if (!timing.contains("finishedMs") && timing.contains("startedMs"))
        timing["finishedMs"] = timing["duration"];
    item.setData(0, Qt::UserRole, row.node);
    item.setData(2, Qt::UserRole, timing);
}

WorkspaceGanttPanel::WorkspaceGanttPanel(WorkspaceState& workspaceState, QWidget& workspaceWidget)
    : workspaceState(workspaceState), workspaceWidget(workspaceWidget)
{
}

QWidget& WorkspaceGanttPanel::build()
{
    auto panel{new QWidget};
    auto layout{new QVBoxLayout(panel)};
    empty = widget_helpers::emptyState("Run the pipeline to measure queue and execution time.");
    layout->addWidget(empty);
    tools = new QWidget;
    tools->setObjectName("timelineTools");
    auto row{new QHBoxLayout(tools)};
    row->setContentsMargins(0, 0, 0, 0);
    auto legend{new QLabel("Ready queue   /   Execution")};
    legend->setWordWrap(true); // beside the buttons, when the panel is narrow
    row->addWidget(legend, 1);
    auto control{[&](QString label, const QString& name, double factor)
                 {
                     auto button{new QPushButton(label)};
                     button->setAccessibleName(name);
                     button->setToolTip(name);
                     row->addWidget(button);
                     connectZoomButton(button, factor);
                 }};
    control("−", "Zoom timeline out", .5);
    control("+", "Zoom timeline in", 2);
    control("Fit run", {}, 0);
    layout->addWidget(tools);
    tree = new HostSafe<GanttTree>;
    tree->setObjectName("ganttRows");
    tree->setAccessibleName("Execution Gantt");
    tree->setRootIsDecorated(false);
    tree->setHeaderLabels({"Step", "State", "Timeline", "Queue", "Run"});
    tree->header()->setStretchLastSection(false);
    tree->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    tree->setItemDelegateForColumn(2, new TimelineDelegate(tree));
    layout->addWidget(tree, 1);
    connectRowSelection();
    return *panel;
}

void WorkspaceGanttPanel::connectZoomButton(QPushButton* button, double factor)
{
    QObject::connect(button, &QPushButton::clicked, &workspaceWidget,
                     [this, factor]
                     {
                         timelineZoom = factor == 0 ? 1 : qBound(1., timelineZoom * factor, 8.);
                         refreshLayout();
                     });
}

void WorkspaceGanttPanel::connectRowSelection()
{
    // A row carries the node it selects: its own step, or the instance a component's step belongs to.
    const auto selectRow{[this](QTreeWidgetItem* item, int)
                         {
                             const QPointer<QWidget> alive{&workspaceWidget};
                             workspaceState.editing.requestSelection(item->data(0, Qt::UserRole).toString());
                             if (alive)
                                 refreshSelection();
                         }};
    tree->onChange(&QTreeWidget::itemClicked, workspaceWidget, selectRow);
    tree->onChange(&QTreeWidget::itemActivated, workspaceWidget, selectRow);
}

void WorkspaceGanttPanel::refreshSelection()
{
    const QString selected{workspaceState.selectedNode()};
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

void WorkspaceGanttPanel::refreshLayout()
{
    tree->setTimelineZoom(timelineZoom);
}

void WorkspaceGanttPanel::refreshGantt()
{
    const Object snapshot{workspaceState.execution.report()};
    const auto reports{snapshot.value("nodes").toObject()};
    const auto scopes{snapshot.value("scopes").toObject()};
    // Show the empty state until a run has produced step reports.
    tree->setVisible(!reports.isEmpty());
    tools->setVisible(!reports.isEmpty());
    empty->setVisible(reports.isEmpty());
    const QList<GanttRow> rows{reports.isEmpty() ? QList<GanttRow>{} : ganttRows(workspaceState.activeGraph(), scopes)};
    // Update items in place so the current row, scroll position and an in-flight click survive progress updates.
    const bool replace{rows != rowsShown};
    if (replace)
    {
        tree->replaceRows(rows.size());
        rowsShown = rows;
    }
    if (rows.isEmpty())
        return;
    const double elapsedMs{snapshot.value("elapsedMs").toDouble()};
    for (int i{0}; i < rows.size(); ++i)
        showRow(*tree->topLevelItem(i), rows[i], reports.value(rows[i].step).toObject(), elapsedMs);
    if (replace)
    {
        refreshLayout();
        refreshSelection();
    }
}
} // namespace smartflow
