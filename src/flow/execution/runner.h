#pragma once
#include <smartflow/types.h>
#include <QtCore/QByteArray>
#include <QtCore/QMap>
#include <QtCore/QStringList>
#include <atomic>
#include <functional>
#include <memory>
#include <optional>

namespace smartflow
{
class Registry;

using Observer = std::function<void(const Object&)>;
using Cache = QMap<QByteArray, QJsonValue>;

inline constexpr int runThreadLimit{64};

struct ExecutionOptions
{
    enum Mode
    {
        Sequential,
        Parallel
    } mode{Sequential};

    int maxThreads{1}; // 1..runThreadLimit, shared by every step running at once in Parallel mode
};

/// @brief A validated graph and its registered operations, shared by copies of the plan.
class ExecutionPlan
{
  public:
    ExecutionPlan(const Object& graph, const Registry& registry);
    bool matches(const Object& graph, const Registry& registry) const;
    QStringList diagnostics() const;
    Object run(const Object& context, const std::atomic_bool& stop, Observer updates = {}, Cache* cache = nullptr,
               ExecutionOptions options = {}) const;

  private:
    friend Object execute(const Object&, const Registry&, const Object&, const std::atomic_bool&, Observer, Cache*,
                          ExecutionOptions);
    struct Data;
    std::shared_ptr<const Data> data;
};

/// @brief Keeps the latest plan. Copies can independently prepare another graph on a worker.
class ExecutionPlanCache
{
  public:
    ExecutionPlan prepare(const Object& graph, const Registry& registry);

  private:
    std::optional<ExecutionPlan> current;
};

// The run has id, graph, phase, nodes {id:{status,readyMs,startedMs,finishedMs,fraction,reason,preview}},
// outputs {id:value of the primary output}, values {id:{port:value}}, completed, total, elapsedMs,
// scopes and diagnostics. An instance runs as its steps: each has its own entry under its step ID (see
// flattened), the instance has a summary entry, and completed and total count steps. Status is waiting, ready, running,
// reused, complete, failed, skipped or cancelled. A failed step skips its consumers and other branches finish; the
// phase is failed once they have. Updates arrive on the calling thread. Sequential mode invokes operations on the
// calling thread, Parallel mode on one scheduler thread per running step.
Object execute(const Object& graph, const Registry&, const Object& context, const std::atomic_bool& stop,
               Observer updates = {}, Cache* cache = nullptr, ExecutionOptions options = {});
} // namespace smartflow
