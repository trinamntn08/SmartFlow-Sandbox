#include "demo.h"
#include <smartflow/pythonOperation.h>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
using namespace smartflow;

namespace demo
{
QString prefix()
{
    return QDir::cleanPath(QCoreApplication::applicationDirPath() + "/..");
}

QString python()
{
    return prefix() + "/libexec/python/python.exe";
}

QString worker()
{
    return prefix() + "/python/smartflow/worker.py";
}

static Object number(QString label, double value)
{
    return {{"label", label}, {"default", value}};
}

static Object descriptor(QString id, QString title, Object inputs)
{
    Object contract{ref(id)};
    contract["title"] = title;
    contract["inputs"] = inputs;
    contract["output"] = Object{{"port", "number"}, {"schema", "number@1"}};
    return contract;
}

static Object algorithm(QString id, QString title, Object fields)
{
    Object implementation{ref(id)};
    implementation["title"] = title;
    implementation["parameters"] = fields;
    // The demo steps keep no shared state, so several may run at once.
    implementation["execution"] = Object{{"reentrant", true}};
    return implementation;
}

Registry registry()
{
    // Both desktop and command-line programs use these sample number operations.
    Registry registry;
    registry.add(
        {descriptor("number.source", "Number source", {}),
         {{algorithm("constant", "Constant value", {{"value", number("Value", 7)}}), [](const Invocation& invocation)
           {
               return invocation.context.value("number").isDouble() ? invocation.context.value("number")
                                                                    : invocation.params.value("value");
           }}}});
    auto fields{Object{{"factor", number("Factor", 3)}}};
    registry.add({descriptor("number.scale", "Scale number", {{"number", "number@1"}}),
                  {{algorithm("multiply-python", "Multiply · Python", fields),
                    pythonOperation(python(), worker(), prefix() + "/examples/scale.py", "scale")},
                   {algorithm("multiply-native", "Multiply · C++", fields), [](const Invocation& invocation) {
                        return invocation.inputs.value("number").toDouble() *
                               invocation.params.value("factor").toDouble();
                    }}}});
    return registry;
}

void addPython(Registry& registry, const Object& descriptor, const Array& algorithms, QString interpreter)
{
    // Turn the host's trusted module and function registrations into native operations.
    Step step{descriptor, {}};
    for (auto algorithmValue : algorithms)
    {
        auto algorithm{algorithmValue.toObject()};
        step.algorithms.append(
            {algorithm["descriptor"].toObject(),
             pythonOperation(interpreter, worker(), algorithm["module"].toString(), algorithm["function"].toString())});
    }
    registry.add(std::move(step));
}
} // namespace demo
