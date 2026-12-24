#pragma once
#include <smartflow/types.h>
#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE
class QLabel;
class QTreeWidgetItem;
class QWidget;
class QPushButton;
QT_END_NAMESPACE

namespace smartflow
{
struct WorkspaceState;
class WorkflowWorkspaceWidget;
class TimelineTree;

/// @brief A step of the run and its label in the timeline.
struct TimelineRow
{
    QString label;
    QString step;
    QString node;

    friend bool operator==(const TimelineRow& a, const TimelineRow& b)
    {
        return a.label == b.label && a.step == b.step && a.node == b.node;
    }
};

// A component's internal steps appear in their definition order.
QList<TimelineRow> timelineRows(const Object& graph, const Object& scopes);
void showRow(QTreeWidgetItem& item, const TimelineRow& row, const Object& report, double elapsedMs);

/// @brief Builds and refreshes the execution timeline.
class WorkspaceGantt
{
  public:
    WorkspaceGantt(WorkspaceState& workspaceState, WorkflowWorkspaceWidget& workspaceWidget);

    QWidget& build();
    void refreshGantt();
    void refreshSelection();
    void refreshLayout();

  private:
    void connectZoomButton(QPushButton* button, double factor);
    void connectRowSelection();

    WorkspaceState& workspaceState;
    WorkflowWorkspaceWidget& workspaceWidget;
    QWidget* tools{nullptr};
    TimelineTree* tree{nullptr};
    QLabel* empty{nullptr};
    double timelineZoom{1};
    QList<TimelineRow> rowsShown;
};
} // namespace smartflow
