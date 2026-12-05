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

/// @brief Builds parameter fields and displays step and run details.
class WorkspaceInspection
{
  public:
    explicit WorkspaceInspection(WorkspaceState& workspaceState);

    // A value editor made by buildFields; show puts a value into it unless the person is changing it.
    struct Field
    {
        QString name;
        QWidget* editor;
        std::function<void(QJsonValue)> show;
    };

    QList<Field> buildFields(QVBoxLayout* layout, const Object& algorithm, const Object& params, QString prefix,
                             std::shared_ptr<bool> live, std::function<void(QString, QJsonValue)> commit);
    void refreshInspector();
    void refreshUseRun();
    void refreshRun();

  private:
    WorkspaceState& workspaceState;
};
} // namespace smartflow
