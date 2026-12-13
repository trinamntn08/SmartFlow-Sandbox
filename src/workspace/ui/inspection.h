#pragma once
#include <smartflow/types.h>
#include <QList>
#include <QString>
#include <functional>
#include <memory>

QT_BEGIN_NAMESPACE
class QVBoxLayout;
class QWidget;
QT_END_NAMESPACE

namespace smartflow
{
struct WorkspaceState;
class WorkspaceUi;

/// @brief Builds parameter fields and displays step and run details.
class WorkspaceInspection
{
  public:
    WorkspaceInspection(WorkspaceState& workspaceState, WorkspaceUi& workspaceUi);

    // A value editor made by buildFields; show puts a value into it unless the person is changing it.
    struct Field
    {
        QString name;
        QWidget* editor;
        std::function<void(QJsonValue)> show;
    };

    QList<Field> buildFields(QVBoxLayout* layout, const Object& algorithm, const Object& params, QString prefix,
                             std::shared_ptr<bool> live, std::function<void(QString, QJsonValue, bool)> commit);
    void refreshInspector();
    void refreshUseRun();
    void refreshSelectedRun();
    void refreshRun();
    void travelFromKeyboard(bool back);
    void discardDrafts(); // the next refresh builds the inspector again
    void silence();       // the inspector's controls stop committing

  private:
    WorkspaceState& workspaceState;
    WorkspaceUi& workspaceUi;
    // What the inspector shows. Its callbacks are turned off when its body or the workspace state goes away.
    Object inspectorGraph;
    QString inspectorId;
    QString focusAfterCommit;
    std::shared_ptr<bool> inspectorLive;
};
} // namespace smartflow
