#pragma once
#include "../../applog/panel/logPanelWidget.h"

QT_BEGIN_NAMESPACE
class QCheckBox;
class QPushButton;
class QSplitter;
QT_END_NAMESPACE

namespace smartflow
{
struct WorkspaceState;

/// @brief A session-only view over the active workspace's bounded history.
class WorkspaceLogWidget final : public applog::LogPanelWidget
{
  public:
    WorkspaceLogWidget(WorkspaceState& state, QPushButton& toggle, QSplitter& split);
    void refreshSelection();

  private:
    void connectControls(QPushButton& toggle);
    void refreshWorkspaceFilter();
    bool accepts(const applog::Event& event) const override;
    void refreshChoices(const applog::LogModel& log) override;
    QString fieldsText(const applog::Event& event) const override;
    void showExportError(const QString& message) override;
    void activateNode(int row);

    WorkspaceState& state;
    QComboBox* run;
    QCheckBox* selection;
    QJsonValue runId; // null for all runs
    QJsonValue selected;
};
} // namespace smartflow
