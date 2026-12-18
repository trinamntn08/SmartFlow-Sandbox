#pragma once
#include <smartflow/types.h>
#include <QList>
#include <QString>
#include <functional>
#include <memory>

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
struct Step;
struct WorkspaceState;
class WorkflowWorkspaceWidget;

/// @brief Builds parameter fields and displays step and run details.
class WorkspaceInspection
{
  public:
    WorkspaceInspection(WorkspaceState& workspaceState, WorkflowWorkspaceWidget& workspaceWidget);

    // An input widget made by buildFields. The show callback updates it between edits.
    struct Field
    {
        QString name;
        QWidget* inputWidget;
        std::function<void(QJsonValue)> show;
    };

    QList<Field> buildFields(QVBoxLayout* layout, const Object& algorithm, const Object& params, QString prefix,
                             std::shared_ptr<bool> live, std::function<void(QString, QJsonValue, bool)> commit);
    QWidget& build();
    void refreshInspector();
    void refreshSelectedRun();
    void travelFromKeyboard(bool back);
    void commitFocusedParameter();
    void discardDrafts(); // the next refresh builds the inspector again
    void silence();       // the inspector's controls stop committing

  private:
    void connectAlgorithmChoice(QComboBox* box, const Step* step, int selectedIndex, const Object& node,
                                const std::shared_ptr<bool>& live);
    void connectInputChoice(QComboBox* choice, const Object& to, const std::shared_ptr<bool>& live);
    void connectNodeRemoval(QPushButton* remove, const QString& id, const std::shared_ptr<bool>& live);

    WorkspaceState& workspaceState;
    WorkflowWorkspaceWidget& workspaceWidget;
    QScrollArea* inspector{nullptr};
    QLabel* reportLabel{nullptr};
    // What the inspector shows. Its callbacks are turned off when its body or the workspace state goes away.
    Object inspectorGraph;
    QString inspectorId;
    QString focusAfterCommit;
    std::shared_ptr<bool> inspectorLive;
};
} // namespace smartflow
