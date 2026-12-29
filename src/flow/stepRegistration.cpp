#include "stepRegistration.h"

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

QStringList parameterIssues(const QList<Parameter>& parameters, const Object& saved, const QString& prefix,
                            std::optional<DraftFields> draft)
{
    QStringList invalid;
    for (const Parameter& parameter : parameters)
    {
        const Number* number{std::get_if<Number>(&parameter.kind)};
        if (draft && !saved.contains(parameter.name))
            continue;
        if (draft == DraftFields::Integers && (!number || !number->integer))
            continue;
        const QJsonValue value{saved.contains(parameter.name) ? saved.value(parameter.name) : defaultValue(parameter)};
        const QString issue{parameter.typeIssue(value)};
        if (!issue.isEmpty())
        {
            if (draft)
                return {issue};
            invalid.append(prefix + issue);
        }
        else if (!draft && number && !number->issue(value.toDouble()).isEmpty())
            invalid.append(prefix + "invalid " + parameter.name + ".");
    }
    return invalid;
}
} // namespace smartflow::detail
