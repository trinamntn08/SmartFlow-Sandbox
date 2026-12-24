#include "stepRegistry.h"
#include "internal.h"
#include "stepDescriptors.h"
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
    QString stepTypeKey{referenceKey(step.descriptor)};
    if (entries.contains(stepTypeKey))
        fail("Duplicate step type " + stepTypeKey);
    if (step.descriptor["id"] == "smartflow.component")
        fail("The step type ID smartflow.component is reserved for component instances.");
    entries.insert(stepTypeKey, std::move(step));
}

const Step* Registry::step(Object reference) const
{
    auto entry{entries.constFind(referenceKey(reference))};
    return entry == entries.cend() ? nullptr : &entry.value();
}

const Implementation* Registry::algorithm(const Step* step, Object reference) const
{
    const detail::VersionedReference requested{detail::VersionedReference::fromJson(reference)};
    if (step)
        for (const Implementation& algorithm : step->algorithms)
        {
            const detail::VersionedReference candidate{detail::VersionedReference::fromJson(algorithm.descriptor)};
            if (candidate.id == requested.id && candidate.version == requested.version)
                return &algorithm;
        }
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
    return detail::algorithmDescriptor(algorithm).defaults();
}

Object outputsOf(const Object& stepType)
{
    const detail::StepTypePorts ports{detail::stepTypePorts(stepType)};
    Object outputs;
    for (auto output{ports.outputs.constBegin()}; output != ports.outputs.constEnd(); ++output)
        outputs.insert(output.key(), output.value());
    return outputs;
}
} // namespace smartflow
