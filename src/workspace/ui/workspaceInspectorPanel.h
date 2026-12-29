#pragma once
#include "../workspaceHistory.h"
#include "parameterForm.h"
#include <smartflow/types.h>
#include <QString>
#include <QStringList>
#include <memory>
#include <optional>

QT_BEGIN_NAMESPACE
class QLabel;
class QScrollArea;
class QComboBox;
class QPushButton;
class QVBoxLayout;
class QWidget;
QT_END_NAMESPACE

namespace smartflow
{
template <class Control> class HostSafe;
struct Method;
struct Port;
struct Step;
struct WorkspaceState;

/// @brief Builds parameter fields and displays step and run details.
class WorkspaceInspectorPanel
{
  public:
    WorkspaceInspectorPanel(WorkspaceState& workspaceState, QWidget& workspaceWidget);

    QWidget& build();
    void refreshInspector();
    void refreshSelectedRun();
    void travelFromKeyboard(WorkspaceHistory::Direction direction);
    void commitFocusedParameter();
    bool hasFocusedDraft() const;
    void discardDrafts(); // the next refresh builds the inspector again
    void silence();       // the inspector's controls stop committing

  private:
    void addHeading(QVBoxLayout& layout, const Object& node, const std::optional<Step>& step,
                    const std::optional<Method>& method);
    void addMethodChoice(QVBoxLayout& layout, const Object& node, const std::shared_ptr<bool>& live);
    void addParameters(QVBoxLayout& layout, const Object& node, const Method& method);
    void addInputs(QVBoxLayout& layout, const Object& graph, const QString& id, const QList<Port>& inputs,
                   const std::shared_ptr<bool>& live);
    void addReportAndRemoval(QVBoxLayout& layout, const Object& graph, const QString& id,
                             const std::shared_ptr<bool>& live);
    void connectMethodChoice(HostSafe<QComboBox>* box, const Step* step, int selectedIndex, const Object& node,
                             const std::shared_ptr<bool>& live);
    void connectInputChoice(HostSafe<QComboBox>* choice, const Object& to, const std::shared_ptr<bool>& live);
    void connectNodeRemoval(QPushButton* remove, const QString& id, const std::shared_ptr<bool>& live);

    WorkspaceState& workspaceState;
    QWidget& workspaceWidget;
    QScrollArea* inspector{nullptr};
    QLabel* reportLabel{nullptr};
    // What the inspector shows. Its callbacks are turned off when its body or the workspace state goes away.
    Object inspectorGraph;
    QString inspectorId;
    QStringList outputNames; // of the inspected step, as declared
    QString focusAfterCommit;
    std::shared_ptr<bool> inspectorLive;
    std::unique_ptr<ParameterForm> parameterForm;
};
} // namespace smartflow
