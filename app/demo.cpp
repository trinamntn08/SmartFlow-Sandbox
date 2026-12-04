#include "demo.h"
#include <smartflow/Python.h>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
using namespace smartflow;
namespace demo {
QString prefix() { return QDir::cleanPath(QCoreApplication::applicationDirPath() + "/.."); }
QString python() { return prefix() + "/libexec/python/python.exe"; }
QString worker() { return prefix() + "/python/smartflow/worker.py"; }
static Object number(QString label, double value) { return {{"label", label}, {"default", value}}; }
static Object descriptor(QString id, QString title, Object inputs) {
    auto d = ref(id);
    d["title"] = title;
    d["inputs"] = inputs;
    d["output"] = Object{{"port", "number"}, {"schema", "number@1"}};
    return d;
}
static Object algorithm(QString id, QString title, Object fields) {
    auto d = ref(id);
    d["title"] = title;
    d["parameters"] = fields;
    // The demo steps keep no shared state, so several may run at once.
    d["execution"] = Object{{"reentrant", true}};
    return d;
}
Registry registry() {
    Registry r;
    r.add(
        {descriptor("number.source", "Number source", {}),
         {{algorithm("constant", "Constant value", {{"value", number("Value", 7)}}), [](const Invocation& c) {
               return c.context.value("number").isDouble() ? c.context.value("number")
                                                           : c.params.value("value");
           }}}});
    auto fields = Object{{"factor", number("Factor", 3)}};
    r.add({descriptor("number.scale", "Scale number", {{"number", "number@1"}}),
           {{algorithm("multiply-python", "Multiply · Python", fields),
             pythonOperation(python(), worker(), prefix() + "/examples/scale.py", "scale")},
            {algorithm("multiply-native", "Multiply · C++", fields), [](const Invocation& c) {
                 return c.inputs.value("number").toDouble() * c.params.value("factor").toDouble();
             }}}});
    return r;
}
void addPython(Registry& r, const Object& descriptor, const Array& algorithms, QString interpreter) {
    Step step{descriptor, {}};
    for (auto v : algorithms) {
        auto a = v.toObject();
        step.algorithms.append(
            {a["descriptor"].toObject(),
             pythonOperation(interpreter, worker(), a["module"].toString(), a["function"].toString())});
    }
    r.add(std::move(step));
}
} // namespace demo
