#include "resultCache.h"
#include "executionPlan.h"
#include "../internal.h"
#include <QCryptographicHash>
#include <QJsonDocument>
#include <exception>

namespace smartflow::detail
{
static constexpr qsizetype capacity{256};

static QByteArray cacheKey(const CompiledStep& step, const Object& inputs, const Object& context)
{
    // The declared outputs decide how a stored value is read, so they are part of its identity.
    const Step& declared{*step.registration.step};
    const Method& method{*step.registration.method};
    Array outputs;
    for (const Port& port : declared.outputs)
        outputs.append(Array{port.name, port.type});
    const Array identity{step.id,     declared.id, declared.version, method.id, method.version,
                         step.params, inputs,      context,          outputs};
    return QCryptographicHash::hash(QJsonDocument(identity).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256);
}

ResultCache::ResultCache(Cache* storage, const Registry& registry, const Object& context)
    : storage{storage}, registry{registry}, context{context}
{
    if (storage)
        trim(capacity);
}

// The smallest key goes first. Results used by this run stay, even when more than retain remain.
void ResultCache::trim(qsizetype retain)
{
    if (storage->size() <= retain)
        return; // begin() would copy a cache that is shared with the host
    for (auto entry{storage->begin()}; storage->size() > retain && entry != storage->end();)
        if (usedKeys.contains(entry.key()))
            ++entry;
        else
            entry = storage->erase(entry);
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
        CachedResult result{value, settledOutputPorts(registry, step.registration.step->outputs, value)};
        usedKeys.insert(key);
        return result;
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
    {
        trim(capacity - 1);
        // This run has more steps than the cache holds. The next run looks up the earlier results first, so keep them.
        if (storage->size() >= capacity)
            return;
    }
    storage->insert(key, value);
    usedKeys.insert(key);
}
} // namespace smartflow::detail
