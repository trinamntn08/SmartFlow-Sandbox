#pragma once
#include "runner.h"
#include <optional>

namespace smartflow::detail
{
struct CompiledStep;

struct CachedResult
{
    QJsonValue value;
    Object ports;
};

/// @brief Accesses one coordinator's optional settled results under its registry and context.
class ResultCache
{
  public:
    ResultCache(Cache* storage, const Registry& registry, const Object& context);
    std::optional<CachedResult> lookup(const CompiledStep& step, const Object& inputs, QByteArray& key);
    void store(const QByteArray& key, const QJsonValue& value);

  private:
    Cache* storage;
    const Registry& registry;
    const Object& context;
};
} // namespace smartflow::detail
