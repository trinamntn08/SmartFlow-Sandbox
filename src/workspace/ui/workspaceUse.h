#pragma once
#include "parameterForm.h"
#include <smartflow/stepRegistry.h>
#include <smartflow/types.h>
#include <QStringList>
#include <memory>
#include <optional>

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
    WorkspaceUse(WorkspaceState& workspaceState, WorkflowWorkspaceWidget& workspaceWidget);

    void build(QHBoxLayout* middle);
    void refreshUse(const QStringList& issues);
    void refreshProgress(const Object& snapshot);
    void refreshHistory(bool canUndo, bool canRedo);
    void discardDrafts(); // the controls stop committing and the next refresh builds them again
    void silence();       // the controls stop committing

  private:
    struct ToolControls
    {
        QString tool;
        QList<Parameter> parameters;
    };

    void connectSelectors();
    bool isShown(const ToolControls& wanted) const;

    WorkspaceState& workspaceState;
    WorkflowWorkspaceWidget& workspaceWidget;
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
    std::unique_ptr<ParameterForm> parameterForm;
    std::optional<ToolControls> shown; // the tool and controls already displayed
};
} // namespace smartflow
