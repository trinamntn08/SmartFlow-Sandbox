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

QStringList parameterIssues(const Method& method, const Object& saved, const QString& prefix)
{
    QStringList invalid;
    for (const Parameter& parameter : method.parameters)
    {
        const QJsonValue value{saved.contains(parameter.name) ? saved.value(parameter.name) : defaultValue(parameter)};
        const QString issue{parameter.typeIssue(value)};
        if (!issue.isEmpty())
            invalid.append(prefix + issue);
        else if (const Number * number{std::get_if<Number>(&parameter.kind)};
                 number && !number->issue(value.toDouble()).isEmpty())
            invalid.append(prefix + "invalid " + parameter.name + ".");
    }
    return invalid;
}
} // namespace smartflow::detail
