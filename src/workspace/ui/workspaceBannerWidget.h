#pragma once
#include <QLabel>
#include <QString>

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
    void showIssue(const QString& message);
    void showRecoveryIssue(const QString& message);
    void refresh();

    QString currentIssue;
    QString recoveryIssue;
};
} // namespace smartflow
