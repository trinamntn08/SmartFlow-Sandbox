#pragma once
#include <QLabel>
#include <QStringList>

namespace smartflow
{
struct WorkspaceState;

/// @brief Displays the current diagnostic and any persistent recovery warning.
class WorkspaceBannerWidget final : public QLabel
{
  public:
    WorkspaceBannerWidget(WorkspaceState& state, QWidget* parent);

  private:
    void connectIssues(WorkspaceState& state);
    void showIssues(const QStringList& issues);
    void showRecoveryIssue(const QString& message);
    void refresh();

    QStringList currentIssues;
    QString recoveryIssue;
};
} // namespace smartflow
