#pragma once
#include <QtCore/QString>
#include <optional>

namespace smartflow::detail
{
/// @brief The state of a step or component instance in a run. The report holds it as text.
enum class StepStatus
{
    Waiting,
    Ready,
    Running,
    Reused,
    Complete,
    Failed,
    Skipped,
    Cancelled
};

/// @brief The state of a whole run. The report holds it as text.
enum class RunPhase
{
    Running,
    Complete,
    Failed,
    Cancelled
};

QString statusText(StepStatus status);
QString phaseText(RunPhase phase);

// Read the text of a report back. The format is public and can gain texts, so an unknown one returns no value.
std::optional<StepStatus> statusFromText(const QString& text);
std::optional<RunPhase> phaseFromText(const QString& text);
} // namespace smartflow::detail
