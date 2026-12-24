#include "resultCache.h"
#include "executionPlan.h"
#include "../internal.h"
#include <QCryptographicHash>
#include <QJsonDocument>
#include <exception>

namespace smartflow::detail
{
static constexpr qsizetype capacity{256};

static void trim(Cache& cache, qsizetype retain)
{
    while (cache.size() > retain)
        cache.erase(cache.begin());
}

static QByteArray cacheKey(const CompiledStep& step, const Object& inputs, const Object& context)
{
    // Keep the registered JSON declarations in the cache identity.
    const Object& stepType{step.registration.step->descriptor};
    const Object& algorithm{step.registration.implementation->descriptor};
    const Array identity{step.id,
                         stepType.value("id"),
                         stepType.value("version"),
                         algorithm.value("id"),
                         algorithm.value("version"),
                         step.params,
                         inputs,
                         context,
                         stepType.value("output"),
                         stepType.value("outputs")};
    return QCryptographicHash::hash(QJsonDocument(identity).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256);
}

ResultCache::ResultCache(Cache* storage, const Registry& registry, const Object& context)
    : storage{storage}, registry{registry}, context{context}
{
    if (storage)
        trim(*storage, capacity);
}

std::optional<CachedResult> ResultCache::lookup(const CompiledStep& step, const Object& inputs, QByteArray& key)
{
    if (!storage)
        return {};
    key = cacheKey(step, inputs, context);
    const auto found{storage->constFind(key)};
    if (found == storage->constEnd())
        return {};
    QJsonValue value{found.value()};
    if (value.isUndefined())
        value = QJsonValue();
    try
    {
        return CachedResult{value, settledOutputPorts(registry, step.ports, value)};
    }
    catch (const std::exception&)
    {
        // A corrupt value or a changed validator forces a fresh invocation.
        storage->remove(key);
        return {};
    }
}

void ResultCache::store(const QByteArray& key, const QJsonValue& value)
{
    if (!storage)
        return;
    if (!storage->contains(key))
        trim(*storage, capacity - 1);
    storage->insert(key, value);
}
} // namespace smartflow::detail
