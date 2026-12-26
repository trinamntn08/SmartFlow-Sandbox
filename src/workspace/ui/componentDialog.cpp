#include "componentDialog.h"
#include "../workspaceState.h"
#include "widgetHelpers.h"
#include <smartflow/component.h>
#include <smartflow/stepRegistry.h>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPointer>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

namespace smartflow
{
ComponentDialog::ComponentDialog(WorkspaceState& workspaceState, QWidget* parent)
    : QDialog(parent), workspaceState(workspaceState), graph(workspaceState.activeGraph())
{
    setObjectName("componentDialog");
    setWindowTitle("Create component");
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_WindowPropagation);
    resize(660, 620);
    auto layout{new QVBoxLayout(this)};
    layout->setSpacing(6);
    title = new QLineEdit;
    title->setObjectName("componentTitle");
    title->setAccessibleName("Title");
    title->setPlaceholderText("Shown on the node, for example Scale twice");
    addField(*layout, "&Title", *title);
    addSteps(*layout);
    addSections(*layout);
    addMessages(*layout);
    addButtons(*layout);
    for (Section& section : sections)
        connect(section.table, &QTableWidget::itemChanged, this,
                [this, &section](QTableWidgetItem* item) { rememberEdit(section, *item); });
    connect(steps, &QListWidget::itemChanged, this,
            [this]
            {
                showCandidates();
                issue->hide();
            });
    connect(title, &QLineEdit::textEdited, issue, &QWidget::hide);
    // A refusal is on the banner too. Leaving without a component shows the graph's own state again.
    connect(this, &QDialog::rejected, this,
            [this]
            {
                if (refused)
                    this->workspaceState.reportValidation();
            });
    showCandidates();
}

ComponentDialog::~ComponentDialog()
{
    // The window still hides after this destructor, which ends an edit in a table. Drop only the dialog's own
    // connections: Qt's accessibility cache has to hear that the dialog is destroyed.
    disconnect(this, nullptr, this, nullptr);
    for (const Section& section : sections)
        section.table->disconnect(this);
}

void ComponentDialog::open()
{
    const QPointer<ComponentDialog> dialog{this};
    title->setFocus();
    if (dialog)
        QDialog::open();
}

void ComponentDialog::addField(QVBoxLayout& layout, const QString& label, QWidget& field, int stretch)
{
    auto name{new QLabel(label)};
    name->setBuddy(&field);
    layout.addWidget(name);
    layout.addWidget(&field, stretch);
}

void ComponentDialog::addSteps(QVBoxLayout& layout)
{
    steps = new QListWidget;
    steps->setObjectName("componentNodes");
    steps->setAccessibleName("Steps to package");
    addField(layout, "&Steps to package", *steps, 1);
    const auto selection{workspaceState.projectState.workspace().value("selection").toString()};
    for (const QJsonValue& value : graph["nodes"].toArray())
    {
        const auto node{value.toObject()};
        const auto id{node["id"].toString()};
        const QString name{stepOf(workspaceState.registry, node).value_or(Step{}).title};
        auto item{new QListWidgetItem(name.isEmpty() ? id : id + " · " + name, steps)};
        item->setData(Qt::UserRole, id);
        if (isInstance(node))
        {
            item->setText(item->text() + " (a component; nesting is not supported)");
            item->setFlags(Qt::NoItemFlags);
        }
        else
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
        item->setCheckState(id == selection && !isInstance(node) ? Qt::Checked : Qt::Unchecked);
    }
}

void ComponentDialog::addSections(QVBoxLayout& layout)
{
    auto tabs{new QTabWidget};
    tabs->setObjectName("componentTabs");
    for (Section& section : sections)
    {
        QTableWidget* table{section.table = new QTableWidget(0, 4)};
        table->setObjectName("component" + section.title);
        table->setAccessibleName(section.title + " to expose");
        table->setHorizontalHeaderLabels({"Expose", "Step", section.memberTitle, "Name"});
        table->horizontalHeaderItem(3)->setToolTip(
            "The ID the component uses for it: letters, digits, '.', '_' and '-'.");
        table->verticalHeader()->hide();
        table->horizontalHeader()->setStretchLastSection(true);
        table->setSelectionBehavior(QAbstractItemView::SelectRows);
        table->setSelectionMode(QAbstractItemView::SingleSelection);
        table->setTabKeyNavigation(false); // Tab leaves the table; the arrow keys move inside it
        tabs->addTab(table, "&" + section.title);
    }
    layout.addWidget(tabs, 2);
}

void ComponentDialog::addMessages(QVBoxLayout& layout)
{
    auto note{new QLabel("The checked steps become one node of this graph. Undo brings the steps back; "
                         "the component stays in the project library.")};
    note->setObjectName("componentNote");
    note->setWordWrap(true);
    layout.addWidget(note);
    issue = new QLabel;
    issue->setObjectName("componentIssue");
    issue->setTextFormat(Qt::PlainText);
    issue->setWordWrap(true);
    widget_helpers::emphasize(*issue);
    issue->hide();
    layout.addWidget(issue);
}

void ComponentDialog::addButtons(QVBoxLayout& layout)
{
    auto buttons{new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel)};
    layout.addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, [this] { create(); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

QStringList ComponentDialog::chosenSteps() const
{
    QStringList ids;
    for (int i{0}; i < steps->count(); ++i)
        if (steps->item(i)->checkState() == Qt::Checked)
            ids << steps->item(i)->data(Qt::UserRole).toString();
    return ids;
}

void ComponentDialog::showCandidates()
{
    filling = true;
    candidates = componentCandidates(graph, workspaceState.registry, chosenSteps());
    for (Section& section : sections)
    {
        const auto offered = candidates.value(section.key).toArray();
        section.table->setRowCount(int(offered.size()));
        for (int row{0}; row < offered.size(); ++row)
            showRow(section, row, offered[row].toObject());
    }
    filling = false;
}

void ComponentDialog::showRow(Section& section, int row, const Object& candidate)
{
    const auto step{candidate["node"].toString()};
    const auto member{candidate[section.member].toString()};
    const Object edit{section.edits.value({step, member})};
    // A row that is wired to a step outside the choice is always exposed.
    const bool required{candidate["required"].toBool()};
    auto expose{new QTableWidgetItem};
    expose->setFlags(required ? Qt::NoItemFlags : Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
    expose->setCheckState(required || edit.value("exposed").toBool(candidate["exposed"].toBool()) ? Qt::Checked
                                                                                                  : Qt::Unchecked);
    if (required)
        expose->setToolTip("Connected to a step outside the component.");
    section.table->setItem(row, 0, expose);
    for (int column : {1, 2})
    {
        auto fixed{new QTableWidgetItem(column == 1 ? step : member)};
        fixed->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        section.table->setItem(row, column, fixed);
    }
    section.table->setItem(row, 3, new QTableWidgetItem(edit.value("id").toString(candidate["id"].toString())));
}

void ComponentDialog::rememberEdit(Section& section, const QTableWidgetItem& item)
{
    if (filling)
        return;
    issue->hide(); // the reason was about the choice before this change
    Object& edit{
        section.edits[{section.table->item(item.row(), 1)->text(), section.table->item(item.row(), 2)->text()}]};
    if (item.column() == 0)
        edit["exposed"] = item.checkState() == Qt::Checked;
    if (item.column() == 3)
        edit["id"] = item.text();
}

Object ComponentDialog::choice() const
{
    Object chosen;
    for (const Section& section : sections)
    {
        Array list;
        const auto offered = candidates.value(section.key).toArray();
        for (int row{0}; row < offered.size(); ++row)
        {
            auto entry{offered[row].toObject()};
            entry["exposed"] = section.table->item(row, 0)->checkState() == Qt::Checked;
            entry["id"] = section.table->item(row, 3)->text().trimmed();
            list.append(entry);
        }
        chosen[section.key] = list;
    }
    return chosen;
}

void ComponentDialog::create()
{
    QString reason;
    if (workspaceState.activeGraph() != graph)
        reason = "The graph changed while this dialog was open. Close it and start again.";
    else
    {
        // The host can delete the editor, and this dialog with it, while the component is created.
        const QPointer<QWidget> editor{parentWidget()};
        const QPointer<ComponentDialog> dialog{this};
        workspaceState.componentCommands.createComponent(chosenSteps(), title->text(), choice(), &reason);
        if (!editor || !dialog || !dialog->isVisible())
            return;
    }
    if (reason.isEmpty())
    {
        accept();
        return;
    }
    refused = true;
    issue->setText(reason);
    issue->show();
}
} // namespace smartflow
