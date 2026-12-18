#pragma once
#include "inspection.h"
#include <smartflow/types.h>
#include <QString>
#include <memory>

QT_BEGIN_NAMESPACE
class QComboBox;
class QFrame;
class QLabel;
class QPushButton;
class QScrollArea;
class QWidget;
class QHBoxLayout;
QT_END_NAMESPACE

namespace smartflow
{
struct WorkspaceState;
class WorkflowWorkspaceWidget;

/// @brief Builds the Use panel and updates its controls and results.
class WorkspaceUse
{
  public:
    WorkspaceUse(WorkspaceState& workspaceState, WorkflowWorkspaceWidget& workspaceWidget,
                 WorkspaceInspection& stepInspectorPanel);

    void build(QHBoxLayout* middle);
    void refreshUse(const QString& issue);
    void refreshProgress(const Object& snapshot);
    void refreshHistory(bool canUndo, bool canRedo);
    void discardDrafts(); // the controls stop committing and the next refresh builds them again
    void silence();       // the controls stop committing

  private:
    void connectSelectors();

    WorkspaceState& workspaceState;
    WorkflowWorkspaceWidget& workspaceWidget;
    WorkspaceInspection& stepInspectorPanel;
    QFrame* panel{nullptr};
    QScrollArea* bodyScroll{nullptr};
    QWidget* controls{nullptr};
    QLabel* empty{nullptr};
    QComboBox* toolSelector{nullptr};
    QComboBox* outputSelector{nullptr};
    QLabel* result{nullptr};
    QLabel* progress{nullptr};
    QLabel* issueLabel{nullptr};
    QPushButton* undoButton{nullptr};
    QPushButton* redoButton{nullptr};
    QList<WorkspaceInspection::Field> useFields;
    Object useShown;               // the tool and controls already displayed
    std::shared_ptr<bool> useLive; // invalidates callbacks from the old Use panel controls
};
} // namespace smartflow
