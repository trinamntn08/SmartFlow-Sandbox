#pragma once
#include "executionPlan.h"
#include "resultCache.h"
#include "runPreviews.h"
#include "runScheduler.h"
#include "runWorkers.h"
#include <optional>
#include <vector>

namespace smartflow::detail
{
/// @brief One coordinator's mutable state. Worker threads only post events and poll cancellation.
class RunSession
{
  public:
    RunSession(const std::vector<CompiledStep>& steps, const Registry& registry, const Object& context,
               const std::atomic_bool& stop, RunnerReport& report, Cache* cache, ExecutionOptions options);
    Object run();

  private:
    void finish(int index, bool ok, QJsonValue value, QString reason, double at,
                std::optional<Object> cachedPorts = std::nullopt);
    bool handle(const RunEvent& event);

    const std::vector<CompiledStep>& steps;
    const Registry& registry;
    const Object& context;
    const std::atomic_bool& stop;
    RunnerReport& report;
    ResultCache results;
    RunScheduler scheduler;
    RunPreviews previews;
    std::vector<QByteArray> keys;
    // Destroy workers first so queued events and operation callbacks cannot outlive this session.
    RunWorkers workers;
};
} // namespace smartflow::detail
