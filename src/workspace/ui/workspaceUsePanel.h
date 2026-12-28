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
class QVBoxLayout;
QT_END_NAMESPACE

namespace smartflow
{
struct WorkspaceState;
template <class Control> class HostSafe;

/// @brief Builds the Use panel and updates its controls and results.
class WorkspaceUsePanel
{
  public:
    WorkspaceUsePanel(WorkspaceState& workspaceState, QWidget& workspaceWidget);

    void build(QHBoxLayout* middle);
    void refreshUse(const QStringList& issues);
    void refreshProgress(const Object& snapshot);
    void refreshHistory(bool canUndo, bool canRedo);
    void discardDrafts(); // the controls stop committing and the next refresh builds them again

  private:
    struct ToolControls
    {
        QString tool;
        QList<Parameter> parameters;
    };

    void buildToolSelector(QVBoxLayout* layout);
    void buildOutputSelector(QVBoxLayout* layout);
    void buildResult(QVBoxLayout* layout);
    void buildHistory(QVBoxLayout* layout);
    void connectSelectors();
    Object refreshTools(const QString& wanted); // the chosen instance, or nothing in a graph without one
    void refreshFields(const Object& tool);
    void rebuildFields(const ToolControls& wanted, const Object& params);
    void orderTabStops(const QList<QWidget*>& editors);
    void refreshOutputs(const Object& tool, const QString& wanted);
    void refreshProblems(const QStringList& issues);
    bool isShown(const ToolControls& wanted) const;

    WorkspaceState& workspaceState;
    QWidget& workspaceWidget;
    QFrame* panel{nullptr};
    QScrollArea* bodyScroll{nullptr};
    QWidget* controls{nullptr};
    QLabel* empty{nullptr};
    HostSafe<QComboBox>* toolSelector{nullptr};
    HostSafe<QComboBox>* outputSelector{nullptr};
    QLabel* result{nullptr};
    QLabel* progress{nullptr};
    QLabel* issueLabel{nullptr};
    QPushButton* undoButton{nullptr};
    QPushButton* redoButton{nullptr};
    std::unique_ptr<ParameterForm> parameterForm;
    std::optional<ToolControls> shown; // the tool and controls already displayed
};
} // namespace smartflow
