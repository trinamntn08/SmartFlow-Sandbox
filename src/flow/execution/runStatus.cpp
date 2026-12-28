#include "runStatus.h"

namespace smartflow::detail
{
template <typename Value> struct ReportText
{
    Value value;
    const char* text;
};

static constexpr ReportText<StepStatus> statusTexts[]{
    {StepStatus::Waiting, "waiting"}, {StepStatus::Ready, "ready"},         {StepStatus::Running, "running"},
    {StepStatus::Reused, "reused"},   {StepStatus::Complete, "complete"},   {StepStatus::Failed, "failed"},
    {StepStatus::Skipped, "skipped"}, {StepStatus::Cancelled, "cancelled"},
};

static constexpr ReportText<RunPhase> phaseTexts[]{
    {RunPhase::Running, "running"},
    {RunPhase::Complete, "complete"},
    {RunPhase::Failed, "failed"},
    {RunPhase::Cancelled, "cancelled"},
};

template <typename Value, size_t count> static QString textOf(const ReportText<Value> (&texts)[count], Value value)
{
    for (const ReportText<Value>& entry : texts)
        if (entry.value == value)
            return entry.text;
    return {};
}

template <typename Value, size_t count>
static std::optional<Value> valueOf(const ReportText<Value> (&texts)[count], const QString& text)
{
    for (const ReportText<Value>& entry : texts)
        if (text == QLatin1String(entry.text))
            return entry.value;
    return {};
}

QString statusText(StepStatus status)
{
    return textOf(statusTexts, status);
}

QString phaseText(RunPhase phase)
{
    return textOf(phaseTexts, phase);
}

std::optional<StepStatus> statusFromText(const QString& text)
{
    return valueOf(statusTexts, text);
}

std::optional<RunPhase> phaseFromText(const QString& text)
{
    return valueOf(phaseTexts, text);
}
} // namespace smartflow::detail
