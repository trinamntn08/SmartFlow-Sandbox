#pragma once
#include "runner.h"
#include <QtCore/QSet>
#include <optional>

namespace smartflow::detail
{
struct CompiledStep;

struct CachedResult
{
    QJsonValue value;
    Object ports;
};

/// @brief Accesses one run's optional settled results under its registry and context. A full cache drops the
/// results that this run has neither stored nor reused.
class ResultCache
{
  public:
    ResultCache(Cache* storage, const Registry& registry, const Object& context);
    std::optional<CachedResult> lookup(const CompiledStep& step, const Object& inputs, QByteArray& key);
    void store(const QByteArray& key, const QJsonValue& value);

  private:
    void trim(qsizetype retain);

    Cache* storage;
    const Registry& registry;
    const Object& context;
    QSet<QByteArray> usedKeys; // stored or reused by this run
};
} // namespace smartflow::detail
