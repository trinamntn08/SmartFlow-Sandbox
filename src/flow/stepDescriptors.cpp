#include "stepDescriptors.h"
#include "stepRegistry.h"

namespace smartflow::detail
{
ContractPorts contractPorts(const Object& contract)
{
    ContractPorts ports;
    const auto declaredInputs{contract["inputs"].toObject()};
    const auto optionalInputs{contract["optional"].toArray()};
    for (auto input{declaredInputs.constBegin()}; input != declaredInputs.constEnd(); ++input)
        ports.inputs.insert(input.key(), {input.value(), optionalInputs.contains(input.key())});

    const auto declaredOutputs{contract["outputs"].toObject()};
    for (auto output{declaredOutputs.constBegin()}; output != declaredOutputs.constEnd(); ++output)
        ports.outputs.insert(output.key(), output.value());
    if (contract["outputs"].isObject())
        ports.outputForm = OutputForm::Keyed;

    auto single{contract["output"].toObject()};
    if (single["port"].isString())
    {
        ports.primaryOutput = single["port"].toString();
        ports.outputs.insert(ports.primaryOutput, single["schema"]);
    }
    else if (!ports.outputs.isEmpty())
        ports.primaryOutput = ports.outputs.firstKey();
    return ports;
}

AlgorithmDescriptor algorithmDescriptor(const Object& algorithm)
{
    AlgorithmDescriptor descriptor;
    const auto definitions{algorithm["parameters"].toObject()};
    for (auto definition{definitions.constBegin()}; definition != definitions.constEnd(); ++definition)
    {
        auto field{definition.value().toObject()};
        ParameterDeclaration parameter{field["default"], {}, {}};
        if (field.contains("min"))
            parameter.minimum = field["min"].toDouble();
        if (field.contains("max"))
            parameter.maximum = field["max"].toDouble();
        descriptor.parameters.insert(definition.key(), parameter);
    }

    const auto execution{algorithm["execution"].toObject()};
    descriptor.execution.reentrant = execution["reentrant"].toBool();
    descriptor.execution.threadLimit = execution["threadLimit"].toInt(1);
    for (const QJsonValue name : execution["exclusive"].toArray())
        descriptor.execution.exclusive.append(name.toString());
    return descriptor;
}

int ExecutionPolicy::threads(int budget) const
{
    return qBound(1, threadLimit, budget);
}

Object AlgorithmDescriptor::defaults() const
{
    Object values;
    for (auto parameter{parameters.constBegin()}; parameter != parameters.constEnd(); ++parameter)
        values.insert(parameter.key(), parameter.value().defaultValue);
    return values;
}

Object AlgorithmDescriptor::effectiveParameters(const Object& saved) const
{
    Object values{defaults()};
    for (auto value{saved.constBegin()}; value != saved.constEnd(); ++value)
        values.insert(value.key(), value.value());
    return values;
}

QStringList AlgorithmDescriptor::invalidParameters(const Object& saved) const
{
    QStringList invalid;
    for (auto parameter{parameters.constBegin()}; parameter != parameters.constEnd(); ++parameter)
    {
        const ParameterDeclaration& declaration{parameter.value()};
        const QJsonValue overrideValue{saved.value(parameter.key())};
        const QJsonValue& value{overrideValue.isUndefined() ? declaration.defaultValue : overrideValue};
        if (value.type() != declaration.defaultValue.type() ||
            (value.isDouble() && ((declaration.minimum && value.toDouble() < *declaration.minimum) ||
                                  (declaration.maximum && value.toDouble() > *declaration.maximum))))
            invalid.append(parameter.key());
    }
    return invalid;
}

StepRegistration resolveRegistration(const Registry& registry, const VersionedReference& contract,
                                     const VersionedReference& algorithm)
{
    const Step* step{registry.step({{"id", contract.id}, {"version", contract.version}})};
    return {step, registry.algorithm(step, {{"id", algorithm.id}, {"version", algorithm.version}})};
}
} // namespace smartflow::detail
