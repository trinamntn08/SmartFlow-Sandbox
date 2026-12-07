#pragma once
#include "inspection.h"
#include <smartflow/types.h>
#include <QStringList>
#include <memory>

QT_BEGIN_NAMESPACE
class QHBoxLayout;
QT_END_NAMESPACE

namespace smartflow
{
struct WorkspaceState;
class WorkspaceUi;

/// @brief Builds the Use panel and updates its controls and results.
class WorkspaceUse
{
  public:
    WorkspaceUse(WorkspaceState& workspaceState, WorkspaceUi& workspaceUi);

    void buildUse(QHBoxLayout* middle);
    void refreshUse(const QStringList& issues);
    void discardDrafts(); // the controls stop committing and the next refresh builds them again
    void silence();       // the controls stop committing

  private:
    WorkspaceState& workspaceState;
    WorkspaceUi& workspaceUi;
    QList<WorkspaceInspection::Field> useFields;
    Object useShown;               // the tool and controls already displayed
    std::shared_ptr<bool> useLive; // invalidates callbacks from the old Use panel controls
};
} // namespace smartflow
