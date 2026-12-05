#include "stepRegistry.h"
#include "internal.h"
#include <utility>

namespace smartflow
{
using detail::fail;

Object ref(QString id, int version)
{
    return {{"id", id}, {"version", version}};
}

static QString key(Object reference)
{
    return reference["id"].toString() + "@" + QString::number(reference["version"].toInt());
}

void Registry::add(Step step)
{
    auto contractKey{key(step.descriptor)};
    if (entries.contains(contractKey))
        fail("Duplicate contract " + contractKey);
    if (step.descriptor["id"] == "smartflow.component")
        fail("The contract ID smartflow.component is reserved for component instances.");
    entries.insert(contractKey, std::move(step));
}

const Step* Registry::step(Object reference) const
{
    auto entry{entries.constFind(key(reference))};
    return entry == entries.cend() ? nullptr : &entry.value();
}

const Implementation* Registry::algorithm(const Step* step, Object reference) const
{
    if (step)
        for (auto& algorithm : step->algorithms)
            if (key(algorithm.descriptor) == key(reference))
                return &algorithm;
    return nullptr;
}

QList<Step> Registry::steps() const
{
    return entries.values();
}

Object defaults(const Object& algorithm)
{
    Object defaultValues;
    Object fields{algorithm["parameters"].toObject()};
    for (auto field{fields.begin()}; field != fields.end(); ++field)
        defaultValues[field.key()] = field.value().toObject()["default"];
    return defaultValues;
}

Object outputsOf(const Object& contract)
{
    auto ports{contract["outputs"].toObject()};
    auto single{contract["output"].toObject()};
    if (single["port"].isString())
        ports[single["port"].toString()] = single["schema"];
    return ports;
}
} // namespace smartflow
