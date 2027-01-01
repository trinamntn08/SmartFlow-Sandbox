#pragma once
#include "../event.h"
#include <QFrame>
#include <QStringList>

QT_BEGIN_NAMESPACE
class QComboBox;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QTableView;
class QToolButton;
QT_END_NAMESPACE

namespace smartflow::log
{
class LogFilter;
class LogModel;

/// @brief Shows a log model with filters, details, copy and export. A subclass can add filters and its own wording.
class LogPanelWidget : public QFrame
{
    Q_OBJECT
  public:
    // The level and category filters offer these choices.
    LogPanelWidget(LogModel& model, const QList<Level>& levels, const QStringList& categories,
                   QWidget* parent = nullptr);
    // Lets go of the model. An owner calls this before it tears the model down with other state.
    void silence();

  signals:
    void closeRequested();
    void entryActivated(int row); // the row of the model that got Enter or a double click

  protected:
    // Puts a control behind the category filter. Connect it to refreshFilter().
    void addFilter(QWidget& control);
    void refreshFilter();
    // Whether a filter of the subclass lets the event through.
    virtual bool accepts(const Event& event) const;
    // Fills filters whose choices depend on the events. Runs when events come or go, on Pause and on show.
    virtual void refreshChoices(const LogModel& log);
    bool isAfterPause(const Event& event) const;
    // The part of the details that shows Event::fields, right behind the category.
    virtual QString fieldsText(const Event& event) const;
    virtual void showExportError(const QString& message);
    void showEvent(QShowEvent* event) override;

    QTableView* table;
    QLineEdit* search;

  private:
    void connectControls(LogModel& model, QToolButton& close);
    void connectModel(LogModel& model);
    void updateChoices();
    void refreshRows();
    void followRows(); // moves to the newest row while Follow is on
    void refreshDetails();
    QString entryText(const Event& event) const;
    void copyEntry();
    void exportRows();

    LogFilter* rows;
    QHBoxLayout* filters;
    QPlainTextEdit* text;
    QLabel* summary;
    QComboBox* level;
    QComboBox* category;
    QToolButton* follow;
    QToolButton* pause;
    QToolButton* details;
    QToolButton* copy;
    QToolButton* save;
    QToolButton* clear;
    QString shownDetails;
    bool hasNewRows{false}; // since the last refreshRows()
};
} // namespace smartflow::log
