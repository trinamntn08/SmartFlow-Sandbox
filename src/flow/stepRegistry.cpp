#include "stepRegistry.h"
#include "internal.h"
#include <cmath>
#include <exception>
#include <utility>

namespace smartflow
{
using detail::fail;
using detail::referenceKey;

Object ref(QString id, int version)
{
    return {{"id", id}, {"version", version}};
}

void Registry::add(Step step)
{
    QString contractKey{referenceKey(step.descriptor)};
    if (entries.contains(contractKey))
        fail("Duplicate contract " + contractKey);
    if (step.descriptor["id"] == "smartflow.component")
        fail("The contract ID smartflow.component is reserved for component instances.");
    entries.insert(contractKey, std::move(step));
}

const Step* Registry::step(Object reference) const
{
    auto entry{entries.constFind(referenceKey(reference))};
    return entry == entries.cend() ? nullptr : &entry.value();
}

const Implementation* Registry::algorithm(const Step* step, Object reference) const
{
    if (step)
        for (auto& algorithm : step->algorithms)
            if (referenceKey(algorithm.descriptor) == referenceKey(reference))
                return &algorithm;
    return nullptr;
}

QList<Step> Registry::steps() const
{
    return entries.values();
}

void Registry::addOutputValidator(QString schema, OutputValidator validator)
{
    if (schema.isEmpty() || !validator)
        fail("An output validator requires a schema and a callback.");
    if (hasOutputValidator(schema))
        fail("Duplicate output validator for " + schema + ".");
    outputValidators.insert(schema, std::move(validator));
}

bool Registry::hasOutputValidator(const QString& schema) const
{
    return outputValidators.contains(schema);
}

QString Registry::outputIssue(const QString& schema, const QJsonValue& value) const
{
    if (schema == "number@1" && (!value.isDouble() || !std::isfinite(value.toDouble())))
        return "Expected a finite number.";
    auto validator{outputValidators.constFind(schema)};
    if (validator == outputValidators.cend())
        return {};
    try
    {
        return validator.value()(value);
    }
    catch (const std::exception& error)
    {
        const QString message{QString::fromUtf8(error.what())};
        if (!message.isEmpty())
            return message;
    }
    catch (...)
    {
    }
    return "The output validator threw an exception.";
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
