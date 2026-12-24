#pragma once
#include <QString>
#include <functional>
#include <memory>

namespace smartflow
{
class WorkflowWorkspaceWidget;
}

namespace smartflow::desktop
{
struct DesktopOptions;

/// @brief Owns the workspace widget and an optional hook to attach a custom Viewer after startup options are applied.
struct DesktopWorkspace
{
    std::unique_ptr<WorkflowWorkspaceWidget> workspaceWidget;
    std::function<void(WorkflowWorkspaceWidget&)> attachViewer;
};

void initializeDesktop();
int launchDesktop(const DesktopOptions& startup, DesktopWorkspace (*createWorkspace)(const QString& autosaveFile));
} // namespace smartflow::desktop
