#include "workspaceComponents.h"
#include "../workspaceState.h"
#include "widgetHelpers.h"
#include <smartflow/workflowWorkspaceWidget.h>
#include <smartflow/component.h>
#include <smartflow/workspaceData.h>
#include <smartflow/graphData.h>
#include <smartflow/validation.h>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <utility>

namespace smartflow
{
// Components live with the graph's other editing actions; their submenus follow the library.
WorkspaceComponents::WorkspaceComponents(WorkspaceState& workspaceState, WorkflowWorkspaceWidget& workspaceWidget)
    : workspaceState(workspaceState), workspaceWidget(workspaceWidget)
{
}

void WorkspaceComponents::build(QMenu& graphMenu)
{
    menu = graphMenu.addMenu("Components");
    menu->setObjectName("componentsMenu");
    menu->setAccessibleName("Components");
    menu->addAction("Create component…", &workspaceWidget, [this] { openComponentDialog(); });
    insertMenu = menu->addMenu("Insert");
    insertMenu->setObjectName("componentInsert");
    expandAction = menu->addAction("Expand selected component", &workspaceWidget,
                                   [this]
                                   {
                                       workspaceState.componentCommands.expandInstance(
                                           workspaceState.projectState.workspace().value("selection").toString());
                                   });
    updateAction = menu->addAction("Update selected from library", &workspaceWidget,
                                   [this]
                                   {
                                       workspaceState.componentCommands.updateInstance(
                                           workspaceState.projectState.workspace().value("selection").toString());
                                   });
    copyAction = menu->addAction("Edit a copy of selected…", &workspaceWidget,
                                 [this]
                                 {
                                     const QString selection{
                                         workspaceState.projectState.workspace().value("selection").toString()};
                                     workspaceState.componentCommands.editCopy(
                                         findNode(workspaceState.graph(), selection).value("component").toObject());
                                 });
    menu->addSeparator();
    removeMenu = menu->addMenu("Remove from library");
    removeMenu->setObjectName("componentRemove");
    menu->addAction("Import component…", &workspaceWidget, [this] { importComponent(); });
    exportMenu = menu->addMenu("Export component…");
    exportMenu->setObjectName("componentExport");
}

void WorkspaceComponents::setVisible(bool visible)
{
    menu->menuAction()->setVisible(visible);
}

void WorkspaceComponents::dismissDialog()
{
    if (componentDialog)
    {
        componentDialog->disconnect();
        delete componentDialog.data();
    }
}

void WorkspaceComponents::refreshComponents()
{
    const Object selected{
        findNode(workspaceState.graph(), workspaceState.projectState.workspace().value("selection").toString())};
    const Object state{{"components", workspaceState.projectState.project().value("components")},
                       {"selected", selected}};
    if (state == componentsShown)
        return;
    componentsShown = state;
    const bool instance{isInstance(selected) && componentIssue(selected["component"].toObject()).isEmpty()};
    expandAction->setEnabled(instance);
    copyAction->setEnabled(instance);
    updateAction->setEnabled(!workspaceState.componentCommands.libraryUpdate(selected).isEmpty());
    // A submenu that is replaced may be the one whose action is running, so it is deleted later.
    for (QMenu* submenu : {insertMenu, removeMenu, exportMenu})
    {
        for (QMenu* old : submenu->findChildren<QMenu*>(QString(), Qt::FindDirectChildrenOnly))
            old->deleteLater();
        submenu->clear();
    }
    auto label{[](const Object& component)
               {
                   return QString("%1 (%2 v%3)")
                       .arg(component["title"].toString(), component["id"].toString(),
                            QString::number(component["version"].toInteger()))
                       .replace("&", "&&");
               }};
    const QList<Object> entries{workspaceState.componentCommands.components()};
    QAction* held{exportMenu->addAction(
        "Selected instance", &workspaceWidget,
        [this]
        {
            const QString selection{workspaceState.projectState.workspace().value("selection").toString()};
            exportComponent(findNode(workspaceState.graph(), selection).value("component").toObject());
        })};
    held->setEnabled(instance);
    for (const Object& component : entries)
    {
        QMenu* choice{insertMenu->addMenu(label(component))};
        QAction* whole{choice->addAction("As one node", &workspaceWidget,
                                         [this, component]
                                         { workspaceState.componentCommands.insertComponent(component, true); })};
        choice->addAction("As separate steps", &workspaceWidget,
                          [this, component] { workspaceState.componentCommands.insertComponent(component, false); });
        choice->setDefaultAction(whole);
        removeMenu->addAction(
            label(component), &workspaceWidget,
            [this, component]
            {
                const QPointer<WorkflowWorkspaceWidget> owner{&workspaceWidget};
                const qint64 version{component["version"].toInteger()};
                const QString id{component["id"].toString()};
                const QString message{
                    QString("Remove %1 version %2 from the library? This cannot be undone. Nodes that use it keep "
                            "their own copy and keep working.")
                        .arg(component["title"].toString(), QString::number(version))};
                if (widget_helpers::confirmRemoval(owner, "Remove from library", message) && owner)
                    owner->removeComponentVersion(id, version);
            });
        exportMenu->addAction(label(component), &workspaceWidget, [this, component] { exportComponent(component); });
    }
    if (entries.isEmpty())
        for (QMenu* submenu : {insertMenu, removeMenu})
            submenu->addAction("No components in this project")->setEnabled(false);
}

void WorkspaceComponents::importComponent()
{
    const QPointer<WorkflowWorkspaceWidget> owner{&workspaceWidget};
    QString path{QFileDialog::getOpenFileName(owner, "Import component", {}, "JSON (*.json)")};
    if (!owner || path.isEmpty())
        return;
    try
    {
        workspaceState.componentCommands.addComponent(readFile(path));
    }
    catch (const std::exception& e)
    {
        workspaceState.refuse(QString::fromUtf8(e.what()));
    }
}

void WorkspaceComponents::exportComponent(Object component)
{
    const QPointer<WorkflowWorkspaceWidget> owner{&workspaceWidget};
    QString path{QFileDialog::getSaveFileName(owner, "Export component",
                                              component.value("id").toString() + ".component.json", "JSON (*.json)")};
    if (!owner || path.isEmpty())
        return;
    try
    {
        writeFile(path, component);
    }
    catch (const std::exception& e)
    {
        workspaceState.showIssue(QString::fromUtf8(e.what()));
    }
}

// Chooses the steps a new component replaces and what it exposes. The dialog stays open, with the
// reason shown in it, while the choice is refused.
void WorkspaceComponents::openComponentDialog()
{
    if (const QPointer<QDialog> existing{componentDialog})
    {
        existing->raise();
        if (existing)
            existing->activateWindow();
        return;
    }
    auto dialog{new QDialog(&workspaceWidget)};
    componentDialog = dialog;
    dialog->setObjectName("componentDialog");
    dialog->setWindowTitle("Create component");
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setAttribute(Qt::WA_WindowPropagation);
    dialog->resize(660, 620);
    auto layout{new QVBoxLayout(dialog)};
    layout->setSpacing(6);
    auto labelled{[layout](QString text, QWidget* field, int stretch = 0)
                  {
                      auto label{new QLabel(text)};
                      label->setBuddy(field);
                      layout->addWidget(label);
                      layout->addWidget(field, stretch);
                  }};
    auto title{new QLineEdit};
    title->setObjectName("componentTitle");
    title->setAccessibleName("Title");
    title->setPlaceholderText("Shown on the node, for example Scale twice");
    labelled("&Title", title);
    auto steps{new QListWidget};
    steps->setObjectName("componentNodes");
    steps->setAccessibleName("Steps to package");
    labelled("&Steps to package", steps, 1);
    const Object graph{workspaceState.graph()};
    auto selection{workspaceState.projectState.workspace().value("selection").toString()};
    for (const QJsonValue& nodeValue : graph["nodes"].toArray())
    {
        const auto node{nodeValue.toObject()};
        auto id{node["id"].toString()};
        auto name{stepTypeOf(workspaceState.registry, node)["title"].toString()};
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
    auto tabs{new QTabWidget};
    tabs->setObjectName("componentTabs");
    const QStringList names{"Inputs", "Outputs", "Controls"};
    QList<QTableWidget*> tables;
    for (int s{0}; s < 3; ++s)
    {
        auto table{new QTableWidget(0, 4)};
        table->setObjectName("component" + names[s]);
        table->setAccessibleName(names[s] + " to expose");
        table->setHorizontalHeaderLabels({"Expose", "Step", s == 2 ? "Parameter" : "Port", "Name"});
        table->horizontalHeaderItem(3)->setToolTip(
            "The ID the component uses for it: letters, digits, '.', '_' and '-'.");
        table->verticalHeader()->hide();
        table->horizontalHeader()->setStretchLastSection(true);
        table->setSelectionBehavior(QAbstractItemView::SelectRows);
        table->setSelectionMode(QAbstractItemView::SingleSelection);
        table->setTabKeyNavigation(false); // Tab leaves the table; the arrow keys move inside it
        tabs->addTab(table, "&" + names[s]);
        tables << table;
    }
    layout->addWidget(tabs, 2);
    auto note{new QLabel("The checked steps become one node of this graph. Undo brings the steps back; "
                         "the component stays in the project library.")};
    note->setObjectName("componentNote");
    note->setWordWrap(true);
    layout->addWidget(note);
    auto issue{new QLabel};
    issue->setObjectName("componentIssue");
    issue->setTextFormat(Qt::PlainText);
    issue->setWordWrap(true);
    widget_helpers::emphasize(*issue);
    issue->hide();
    layout->addWidget(issue);
    auto buttons{new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel)};
    layout->addWidget(buttons);
    connectComponentDialog(dialog, title, steps, tables, issue, buttons, graph);
    const QPointer<QDialog> open{dialog};
    title->setFocus();
    if (open)
        open->open();
}

void WorkspaceComponents::connectComponentDialog(QDialog* dialog, QLineEdit* title, QListWidget* steps,
                                                 const QList<QTableWidget*>& tables, QLabel* issue,
                                                 QDialogButtonBox* buttons, const Object& graph)
{
    const QStringList sections{"inputs", "outputs", "controls"};
    // rows holds what the checked steps offer; edits what the user changed, by table and row target.
    auto rows{std::make_shared<Object>()};
    auto edits{std::make_shared<QMap<QString, Object>>()};
    auto filling{std::make_shared<bool>(false)};
    auto refused{std::make_shared<bool>(false)};
    auto chosen{[steps]
                {
                    QStringList ids;
                    for (int i{0}; i < steps->count(); ++i)
                        if (steps->item(i)->checkState() == Qt::Checked)
                            ids << steps->item(i)->data(Qt::UserRole).toString();
                    return ids;
                }};
    auto fill{
        [=]
        {
            *filling = true;
            *rows = componentCandidates(graph, workspaceState.registry, chosen());
            for (int s{0}; s < 3; ++s)
            {
                const auto offered{rows->value(sections[s]).toArray()};
                tables[s]->setRowCount(int(offered.size()));
                for (int r{0}; r < offered.size(); ++r)
                {
                    const auto row{offered[r].toObject()};
                    auto member{row[s == 2 ? "param" : "port"].toString()};
                    QString key{QString("%1/%2/%3").arg(s).arg(row["node"].toString(), member)};
                    const Object edit{edits->value(key)};
                    // A row that is wired to a step outside the choice is always exposed.
                    bool required{row["required"].toBool()};
                    auto expose{new QTableWidgetItem};
                    expose->setData(Qt::UserRole, key);
                    expose->setFlags(required ? Qt::NoItemFlags
                                              : Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
                    expose->setCheckState(required || edit.value("exposed").toBool(row["exposed"].toBool())
                                              ? Qt::Checked
                                              : Qt::Unchecked);
                    if (required)
                        expose->setToolTip("Connected to a step outside the component.");
                    tables[s]->setItem(r, 0, expose);
                    for (int column : {1, 2})
                    {
                        auto fixed{new QTableWidgetItem(column == 1 ? row["node"].toString() : member)};
                        fixed->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
                        tables[s]->setItem(r, column, fixed);
                    }
                    tables[s]->setItem(r, 3, new QTableWidgetItem(edit.value("id").toString(row["id"].toString())));
                }
            }
            *filling = false;
        }};
    for (QTableWidget* table : tables)
        QObject::connect(table, &QTableWidget::itemChanged, dialog,
                         [=](QTableWidgetItem* item)
                         {
                             if (*filling)
                                 return;
                             issue->hide(); // the reason was about the choice before this change
                             auto key{table->item(item->row(), 0)->data(Qt::UserRole).toString()};
                             Object edit{edits->value(key)};
                             if (item->column() == 0)
                                 edit["exposed"] = item->checkState() == Qt::Checked;
                             if (item->column() == 3)
                                 edit["id"] = item->text();
                             edits->insert(key, edit);
                         });
    QObject::connect(steps, &QListWidget::itemChanged, dialog, fill);
    QObject::connect(steps, &QListWidget::itemChanged, issue, &QWidget::hide);
    QObject::connect(title, &QLineEdit::textEdited, issue, &QWidget::hide);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog,
                     [=]
                     {
                         Object choice;
                         for (int s{0}; s < 3; ++s)
                         {
                             Array list;
                             const auto offered{rows->value(sections[s]).toArray()};
                             for (int r{0}; r < offered.size(); ++r)
                             {
                                 auto row{offered[r].toObject()};
                                 row["exposed"] = tables[s]->item(r, 0)->checkState() == Qt::Checked;
                                 row["id"] = tables[s]->item(r, 3)->text().trimmed();
                                 list.append(row);
                             }
                             choice[sections[s]] = list;
                         }
                         QString reason;
                         if (workspaceState.graph() != graph)
                             reason = "The graph changed while this dialog was open. Close it and start again.";
                         else
                         {
                             const QPointer<WorkflowWorkspaceWidget> owner{&workspaceWidget};
                             const QPointer<QDialog> open{dialog};
                             workspaceState.componentCommands.createComponent(chosen(), title->text(),
                                                                              std::move(choice), &reason);
                             if (!owner || !open || !open->isVisible())
                                 return;
                         }
                         if (reason.isEmpty())
                         {
                             dialog->accept();
                             return;
                         }
                         *refused = true;
                         issue->setText(reason);
                         issue->show();
                     });
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    // A refusal is on the banner too. Leaving without a component shows the graph's own state again.
    QObject::connect(dialog, &QDialog::rejected, &workspaceWidget,
                     [this, refused]
                     {
                         if (*refused)
                             workspaceState.showIssue(
                                 workspaceState.execution.validationMessage(workspaceState.graph()));
                     });
    fill();
}
} // namespace smartflow
