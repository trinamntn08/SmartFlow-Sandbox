#include "stepRegistration.h"
#include "stepRegistry.h"

namespace smartflow::detail
{
StepRegistration resolveRegistration(const Registry& registry, const VersionedReference& stepType,
                                     const VersionedReference& method)
{
    const Step* step{registry.step({{"id", stepType.id}, {"version", stepType.version}})};
    return {step, registry.method(step, {{"id", method.id}, {"version", method.version}})};
}

Object effectiveParameters(const Method& method, const Object& saved)
{
    Object values{defaults(method)};
    for (auto value{saved.constBegin()}; value != saved.constEnd(); ++value)
        values.insert(value.key(), value.value());
    return values;
}

static bool inRange(const Number& number, double value)
{
    return (!number.min || value >= *number.min) && (!number.max || value <= *number.max);
}

QStringList invalidParameters(const Method& method, const Object& saved)
{
    QStringList invalid;
    for (const Parameter& parameter : method.parameters)
    {
        const QJsonValue fallback{defaultValue(parameter)};
        const QJsonValue value{saved.contains(parameter.name) ? saved.value(parameter.name) : fallback};
        const Number* number{std::get_if<Number>(&parameter.kind)};
        if (value.type() != fallback.type() || (number && !inRange(*number, value.toDouble())))
            invalid.append(parameter.name);
    }
    return invalid;
}
} // namespace smartflow::detail
