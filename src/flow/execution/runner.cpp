#include "runner.h"
#include "executionPlan.h"
#include "runSession.h"
#include <QElapsedTimer>
#include <memory>

namespace smartflow
{
Object execute(const Object& graph, const Registry& registry, const Object& context, const std::atomic_bool& stop,
               Observer updates, Cache* cache, ExecutionOptions options)
{
    // One-shot reports include compilation time, as before.
    QElapsedTimer clock;
    clock.start();
    const ExecutionPlan plan{graph, registry};
    return plan.data->run(clock, context, stop, updates, cache, options);
}

Object ExecutionPlan::run(const Object& context, const std::atomic_bool& stop, Observer updates, Cache* cache,
                          ExecutionOptions options) const
{
    QElapsedTimer clock;
    clock.start();
    const std::shared_ptr<const Data> snapshot{data};
    return snapshot->run(clock, context, stop, updates, cache, options);
}

// The calling thread coordinates the run: it alone changes reports, values and the cache and calls the
// observer. Sequential mode invokes each operation inline. Parallel mode starts one thread per running
// step; those threads only post events back.
Object ExecutionPlan::Data::run(const QElapsedTimer& clock, const Object& context, const std::atomic_bool& stop,
                                const Observer& updates, Cache* cache, ExecutionOptions options) const
{
    detail::RunnerReport report{reportPlan, static_cast<qsizetype>(steps.size()), clock, updates};
    if (!reportPlan.diagnostics.isEmpty())
        return report.snapshot();
    const Object runContext{context};
    detail::RunSession session{steps, registry, runContext, stop, report, cache, options};
    return session.run();
}
} // namespace smartflow
