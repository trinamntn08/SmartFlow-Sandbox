#pragma once
#include <smartflow/types.h>
#include <QDialog>
#include <QMap>
#include <QPair>
#include <QString>
#include <array>

QT_BEGIN_NAMESPACE
class QLabel;
class QLineEdit;
class QListWidget;
class QTableWidget;
class QTableWidgetItem;
class QVBoxLayout;
QT_END_NAMESPACE

namespace smartflow
{
struct WorkspaceState;

/// @brief Chooses the steps a new component replaces and what it exposes. The dialog stays open, with the
/// reason shown in it, while the choice is refused.
class ComponentDialog final : public QDialog
{
  public:
    ComponentDialog(WorkspaceState& workspaceState, QWidget* parent);
    ~ComponentDialog() override;
    void open() override;

  private:
    /// @brief One table: the ports or parameters of the checked steps, and what the person changed in its rows.
    struct Section
    {
        QString key;    // its rows in the candidates and in the choice
        QString title;  // its tab
        QString member; // what a row names in its step
        QString memberTitle;
        QTableWidget* table{nullptr};
        QMap<QPair<QString, QString>, Object> edits; // by step and member; kept while the steps change
    };

    void addField(QVBoxLayout& layout, const QString& label, QWidget& field, int stretch = 0);
    void addSteps(QVBoxLayout& layout);
    void addSections(QVBoxLayout& layout);
    void addMessages(QVBoxLayout& layout);
    void addButtons(QVBoxLayout& layout);
    QStringList chosenSteps() const;
    void showCandidates(); // fills the tables for the checked steps
    void showRow(Section& section, int row, const Object& candidate);
    void rememberEdit(Section& section, const QTableWidgetItem& item);
    Object choice() const; // what the tables expose now
    void create();

    WorkspaceState& workspaceState;
    const Object graph; // the graph when the dialog opened
    QLineEdit* title{nullptr};
    QListWidget* steps{nullptr};
    QLabel* issue{nullptr};
    std::array<Section, 3> sections{{{"inputs", "Inputs", "port", "Port"},
                                     {"outputs", "Outputs", "port", "Port"},
                                     {"controls", "Controls", "param", "Parameter"}}};
    Object candidates;
    bool filling{false};
    bool refused{false};
};
} // namespace smartflow
