#include "demo.h"
#include "runtime.h"
#include <smartflow/pythonOperation.h>
using namespace smartflow;

namespace demo
{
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

void addNumberSteps(Registry& registry)
{
    registry.add(
        {descriptor("number.source", "Number source", {}),
         {{algorithm("constant", "Constant value", {{"value", number("Value", 7)}}), [](const Invocation& invocation)
           {
               return invocation.context.value("number").isDouble() ? invocation.context.value("number")
                                                                    : invocation.params.value("value");
           }}}});
    const Object fields{{"factor", number("Factor", 3)}};
    const QString scaleModule{runtime::prefix() + "/examples/scale.py"};
    registry.add({descriptor("number.scale", "Scale number", {{"number", "number@1"}}),
                  {{algorithm("multiply-python", "Multiply · Python", fields),
                    pythonOperation(runtime::python(), runtime::worker(), scaleModule, "scale")},
                   {algorithm("multiply-native", "Multiply · C++", fields), [](const Invocation& invocation) {
                        return invocation.inputs.value("number").toDouble() *
                               invocation.params.value("factor").toDouble();
                    }}}});
}
} // namespace demo
