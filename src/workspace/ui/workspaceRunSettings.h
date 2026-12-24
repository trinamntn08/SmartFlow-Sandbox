#pragma once
#include <QtCore/QtGlobal>

QT_BEGIN_NAMESPACE
class QCheckBox;
class QComboBox;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QSpinBox;
class QWidget;
QT_END_NAMESPACE

namespace smartflow
{
class WorkspaceExecution;

/// @brief Presents execution scheduling controls in the workspace's native popup.
class WorkspaceRunSettings final
{
  public:
    WorkspaceRunSettings(WorkspaceExecution& execution, QWidget& workspaceWidget);

    void build(QHBoxLayout* header);
    void sync();
    void silence();

  private:
    void connectControls();

    WorkspaceExecution& execution;
    QWidget& workspaceWidget;
    QPushButton* owner{nullptr};
    QWidget* popup{nullptr};
    QComboBox* modeBox{nullptr};
    QSpinBox* threadBox{nullptr};
    QLabel* threadLabel{nullptr};
    QCheckBox* liveBox{nullptr};
};
} // namespace smartflow
