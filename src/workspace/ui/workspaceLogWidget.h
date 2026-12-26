#pragma once
#include <QFrame>

QT_BEGIN_NAMESPACE
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSplitter;
class QTableView;
class QToolButton;
QT_END_NAMESPACE

namespace smartflow
{
struct WorkspaceState;
class LogFilter;

/// @brief A session-only view over the active workspace's bounded history.
class WorkspaceLogWidget final : public QFrame
{
  public:
    WorkspaceLogWidget(WorkspaceState& state, QPushButton& toggle, QSplitter& split);
    void refreshSelection();
    void silence();

  private:
    void showEvent(QShowEvent* event) override;
    void connectControls(QPushButton& toggle, QToolButton& close);
    void connectModel();
    void refreshRuns();
    void refreshFilter();
    void refreshRows();
    void refreshDetails();
    void activateNode(const QModelIndex& index);
    void copyEntry();
    void exportRows();

    WorkspaceState& state;
    LogFilter* rows;
    QTableView* table;
    QPlainTextEdit* text;
    QLabel* summary;
    QLineEdit* search;
    QComboBox* level;
    QComboBox* category;
    QComboBox* run;
    QCheckBox* selection;
    QToolButton* follow;
    QToolButton* pause;
    QToolButton* details;
    QToolButton* copy;
    QToolButton* save;
    QToolButton* clear;
};
} // namespace smartflow
