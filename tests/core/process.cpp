#include "support.h"
#include <smartflow/processOperation.h>
#include <smartflow/pythonOperation.h>

using namespace smartflow;

void processTests()
{
    Invocation call;
    call.params.insert("seed", 7);
    QList<QJsonValue> previews;
    QList<double> fractions;
    call.cancelled = [] { return false; };
    call.publish = [&](QJsonValue value) { previews.append(value); };
    call.progress = [&](double value) { fractions.append(value); };
    const Operation control{pythonOperation(PYTHON, "-c", R"(
import json, sys
value = json.load(sys.stdin)["params"]["seed"]
print(json.dumps({"progress": 0.5}))
print(json.dumps({"preview": value}))
print(json.dumps({"value": value * 3}))
)",
                                            "test")};
    check(control(call) == 21 && fractions == QList<double>{0.5} && previews == QList<QJsonValue>{7});

    // A cancelled operation must not try to start even a missing executable.
    const Operation missing{pythonOperation("absent-interpreter-for-test", "worker", "module", "function")};
    check(throws([&] { missing(call); }));
    call.cancelled = [] { return true; };
    QJsonValue cancelled{QJsonValue::Undefined};
    check(!throws([&] { cancelled = missing(call); }) && cancelled.isNull());

    // A worker can settle without a trailing newline. Cancellation on a provisional event must discard settlement.
    const ProcessWorker worker{PYTHON, {"-c", R"(
import json, sys
print(json.dumps({"preview": json.load(sys.stdin)["seed"]}))
print(json.dumps({"done": True}), end="")
)"}};
    Array events;
    const auto receive = [&](const Object& event) { events.append(event); };
    call.cancelled = [] { return false; };
    check(runProcess(worker, call.params, call, receive).succeeded());
    check(events == Array{Object{{"preview", 7}}, Object{{"done", true}}});
    events = {};
    call.cancelled = [&] { return !events.isEmpty(); };
    check(runProcess(worker, call.params, call, receive).state == ProcessExit::Cancelled);
    check(events == Array{Object{{"preview", 7}}});
}
