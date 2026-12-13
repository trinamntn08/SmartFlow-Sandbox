#pragma once
#include "runner.h"

namespace smartflow::detail
{
inline constexpr qsizetype resultCacheCapacity{256};

inline void trimResultCache(Cache& cache, qsizetype retain = resultCacheCapacity)
{
    while (cache.size() > retain)
        cache.erase(cache.begin());
}

inline void storeResult(Cache& cache, const QByteArray& key, const QJsonValue& value)
{
    if (!cache.contains(key))
        trimResultCache(cache, resultCacheCapacity - 1);
    cache.insert(key, value);
}
} // namespace smartflow::detail
