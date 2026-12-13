#pragma once
#include "executionPlan.h"
#include <QHash>

namespace smartflow::detail
{
class RunScheduler;

/// @brief Tracks provisional ports separately from settled inputs for a single run.
class RunPreviews
{
  public:
    RunPreviews(const std::vector<CompiledStep>& steps, const Object& context, const std::atomic_bool& stop,
                RunnerReport& report, const RunScheduler& scheduler);
    void publish(const CompiledStep& producer, const QJsonValue& value);
    void retire(const CompiledStep& step);

  private:
    Object available(const QString& id) const;
    QJsonValue evaluate(const CompiledStep& step) const;
    bool refresh(int index);

    const std::vector<CompiledStep>& steps;
    const Object& context;
    const std::atomic_bool& stop;
    RunnerReport& report;
    const RunScheduler& scheduler;
    QHash<QString, Object> provisional;
    QHash<QString, Object> derived;
};
} // namespace smartflow::detail
