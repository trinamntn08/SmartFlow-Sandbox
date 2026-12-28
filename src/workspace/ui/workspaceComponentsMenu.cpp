#include "workspaceComponentsMenu.h"
#include "../workspaceState.h"
#include "componentDialog.h"
#include "widgetHelpers.h"
#include <smartflow/component.h>
#include <smartflow/graphData.h>
#include <smartflow/project.h>
#include <QMenu>

namespace smartflow
{
// Components live with the graph's other editing actions; their submenus follow the library.
WorkspaceComponentsMenu::WorkspaceComponentsMenu(WorkspaceState& workspaceState, QWidget& workspaceWidget)
    : workspaceState(workspaceState), workspaceWidget(workspaceWidget), fileDialogs(workspaceState, workspaceWidget)
{
}

void WorkspaceComponentsMenu::build(QMenu& graphMenu)
{
    menu = graphMenu.addMenu("Components");
    menu->setObjectName("componentsMenu");
    menu->setAccessibleName("Components");
    menu->addAction("Create component…", &workspaceWidget, [this] { openComponentDialog(); });
    insertMenu = menu->addMenu("Insert");
    insertMenu->setObjectName("componentInsert");
    expandAction =
        menu->addAction("Expand selected component", &workspaceWidget,
                        [this] { workspaceState.componentCommands.expandInstance(workspaceState.selectedNode()); });
    updateAction =
        menu->addAction("Update selected from library", &workspaceWidget,
                        [this] { workspaceState.componentCommands.updateInstance(workspaceState.selectedNode()); });
    copyAction = menu->addAction("Edit a copy of selected…", &workspaceWidget,
                                 [this]
                                 {
                                     const QString selection{workspaceState.selectedNode()};
                                     workspaceState.componentCommands.editCopy(
                                         componentOf(findNode(workspaceState.activeGraph(), selection)));
                                 });
    menu->addSeparator();
    removeMenu = menu->addMenu("Remove from library");
    removeMenu->setObjectName("componentRemove");
    menu->addAction("Import component…", &workspaceWidget, [this] { fileDialogs.importComponent(); });
    exportMenu = menu->addMenu("Export component…");
    exportMenu->setObjectName("componentExport");
}

void WorkspaceComponentsMenu::setVisible(bool visible)
{
    menu->menuAction()->setVisible(visible);
}

void WorkspaceComponentsMenu::dismissDialog()
{
    delete componentDialog.data();
}

void WorkspaceComponentsMenu::refreshComponents()
{
    const Object selected{findNode(workspaceState.activeGraph(), workspaceState.selectedNode())};
    const Object state{{"components", workspaceState.projectState.project().value("components")},
                       {"selected", selected}};
    if (state == componentsShown)
        return;
    componentsShown = state;
    const bool instance{isInstance(selected) && componentIssue(componentOf(selected)).isEmpty()};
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
    QAction* held{exportMenu->addAction("Selected instance", &workspaceWidget,
                                        [this]
                                        {
                                            const QString selection{workspaceState.selectedNode()};
                                            fileDialogs.exportComponent(
                                                componentOf(findNode(workspaceState.activeGraph(), selection)));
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
                const qint64 version{component["version"].toInteger()};
                const QString id{component["id"].toString()};
                if (!graphsUsingComponent(workspaceState.projectState.project(), id, version).isEmpty())
                {
                    workspaceState.componentCommands.removeComponent(id, version);
                    return;
                }
                const QPointer<QWidget> owner{&workspaceWidget};
                const QString message{QString("Remove %1 version %2 from the library? This cannot be undone.")
                                          .arg(component["title"].toString(), QString::number(version))};
                if (widget_helpers::confirmRemoval(owner, "Remove from library", message) && owner)
                    workspaceState.componentCommands.removeComponent(id, version);
            });
        exportMenu->addAction(label(component), &workspaceWidget,
                              [this, component] { fileDialogs.exportComponent(component); });
    }
    if (entries.isEmpty())
        for (QMenu* submenu : {insertMenu, removeMenu})
            submenu->addAction("No components in this project")->setEnabled(false);
}

void WorkspaceComponentsMenu::openComponentDialog()
{
    if (const QPointer<ComponentDialog> existing{componentDialog})
    {
        existing->raise();
        if (existing)
            existing->activateWindow();
        return;
    }
    auto dialog{new ComponentDialog(workspaceState, &workspaceWidget)};
    componentDialog = dialog;
    dialog->open();
}
} // namespace smartflow
