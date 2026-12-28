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
class GanttTree;
template <class Control> class HostSafe;

/// @brief A step of the run and its label in the Gantt.
struct GanttRow
{
    QString label;
    QString step;
    QString node;

    friend bool operator==(const GanttRow& a, const GanttRow& b)
    {
        return a.label == b.label && a.step == b.step && a.node == b.node;
    }
};

// A component's internal steps appear in their definition order.
QList<GanttRow> ganttRows(const Object& graph, const Object& scopes);
void showRow(QTreeWidgetItem& item, const GanttRow& row, const Object& report, double elapsedMs);

/// @brief Builds and refreshes the Gantt of the run.
class WorkspaceGanttPanel
{
  public:
    WorkspaceGanttPanel(WorkspaceState& workspaceState, QWidget& workspaceWidget);

    QWidget& build();
    void refreshGantt();
    void refreshSelection();
    void refreshLayout();

  private:
    void connectZoomButton(QPushButton* button, double factor);
    void connectRowSelection();

    WorkspaceState& workspaceState;
    QWidget& workspaceWidget;
    QWidget* tools{nullptr};
    HostSafe<GanttTree>* tree{nullptr};
    QLabel* empty{nullptr};
    double timelineZoom{1};
    QList<GanttRow> rowsShown;
};
} // namespace smartflow
