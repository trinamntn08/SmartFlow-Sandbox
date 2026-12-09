#pragma once
#include <QString>

namespace smartflow::desktop
{
struct DesktopWorkspace;
}

namespace demo
{
smartflow::desktop::DesktopWorkspace createDesktopWorkspace(const QString& autosaveFile);
} // namespace demo
