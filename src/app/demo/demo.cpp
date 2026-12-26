#include "demo.h"
#include "runtime.h"
#include <smartflow/pythonOperation.h>
#include <utility>
using namespace smartflow;

namespace demo
{
Method reentrantMethod(QString id, QString title, QList<Parameter> parameters, Operation run)
{
    Method method{std::move(id), std::move(title), std::move(parameters), std::move(run)};
    method.execution.reentrant = true;
    return method;
}

void addNumberSteps(Registry& registry)
{
    Step source;
    source.id = "number.source";
    source.title = "Number source";
    source.outputs = {{"number", "number@1"}};
    source.methods = {reentrantMethod("constant", "Constant value", {{"value", "Value", Number{7}}},
                                      [](const Invocation& invocation)
                                      {
                                          const QJsonValue supplied{invocation.context.value("number")};
                                          return supplied.isDouble() ? supplied : invocation.params.value("value");
                                      })};
    registry.add(source);

    const QList<Parameter> factor{{"factor", "Factor", Number{3}}};
    const QString scaleModule{runtime::prefix() + "/examples/scale.py"};
    Step scale;
    scale.id = "number.scale";
    scale.title = "Scale number";
    scale.inputs = {{"number", "number@1"}};
    scale.outputs = {{"number", "number@1"}};
    scale.methods = {reentrantMethod("multiply-python", "Multiply · Python", factor,
                                     pythonOperation(runtime::python(), runtime::worker(), scaleModule, "scale")),
                     reentrantMethod("multiply-native", "Multiply · C++", factor,
                                     [](const Invocation& invocation) {
                                         return invocation.inputs.value("number").toDouble() *
                                                invocation.params.value("factor").toDouble();
                                     })};
    registry.add(scale);
}
} // namespace demo
