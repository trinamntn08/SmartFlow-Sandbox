#pragma once
#include <QStringList>

QT_BEGIN_NAMESPACE
class QHBoxLayout;
QT_END_NAMESPACE

namespace smartflow
{
struct WorkspaceState;

/// @brief Builds the Use panel and updates its controls and results.
class WorkspaceUse
{
  public:
    explicit WorkspaceUse(WorkspaceState& workspaceState);

    void buildUse(QHBoxLayout* middle);
    void refreshUse(const QStringList& issues);

  private:
    WorkspaceState& workspaceState;
};
} // namespace smartflow
