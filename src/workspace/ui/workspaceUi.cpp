#include "workspaceUi.h"
#include "../workspaceState.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <utility>

namespace smartflow
{
WorkspaceUi::WorkspaceUi(WorkspaceState& workspaceState, QString viewerTitle, QWidget* viewer, QWidget* results)
    : workspaceState(workspaceState), widgets{viewer, results}, layout(workspaceState, *this, std::move(viewerTitle)),
      componentsMenu(workspaceState, *this), use(workspaceState, *this), inspection(workspaceState, *this),
      gantt(workspaceState, *this)
{
}

void WorkspaceUi::refresh()
{
    layout.refresh();
}

void WorkspaceUi::refreshRun()
{
    inspection.refreshRun();
}

void WorkspaceUi::refreshMenus()
{
    layout.refreshMenus();
}

void WorkspaceUi::syncScheduling()
{
    layout.syncScheduling();
}

void WorkspaceUi::showIssue(const QString& message)
{
    widgets.banner->setText(message);
    widgets.banner->setVisible(!message.isEmpty());
}

void WorkspaceUi::discardInspectorDrafts()
{
    inspection.discardDrafts();
}

void WorkspaceUi::discardUseDrafts()
{
    use.discardDrafts();
}

// The inspector and the Use panel are silenced, and the scheduling controls stop reporting changes.
// The component dialog goes while its callbacks can still run.
void WorkspaceUi::detach()
{
    inspection.silence();
    use.silence();
    if (widgets.componentDialog)
    {
        widgets.componentDialog->disconnect();
        delete widgets.componentDialog.data();
    }
    for (QObject* object : QList<QObject*>{widgets.modeBox, widgets.threadBox, widgets.liveBox, widgets.modeSelector,
                                           widgets.useTool, widgets.useOutput, widgets.runSettingsButton})
        if (object)
            object->blockSignals(true);
}
} // namespace smartflow
