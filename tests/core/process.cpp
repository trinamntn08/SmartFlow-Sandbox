#include "support.h"
#include <smartflow/processOperation.h>
#include <smartflow/pythonOperation.h>

using namespace smartflow;

static void responseLifecycle()
{
    Invocation call;
    QList<QJsonValue> previews;
    QList<double> fractions;
    call.publish = [&](QJsonValue value) { previews.append(value); };
    call.progress = [&](double value) { fractions.append(value); };
    const auto run = [&](const QString& replies)
    { return pythonOperation(PYTHON, "-c", "import sys; sys.stdin.read(); " + replies, "test")(call); };
    check(run(R"(print('{"preview":{},"progress":0.4,"value":null}'))").isNull());
    check(previews == QList<QJsonValue>{Object{}} && fractions == QList<double>{0.4});
    check(run(R"(print('{"value":{}}'))") == Object{});
    check(run(R"(print('{"value":[]}'))") == Array{});
    const auto failure = [&](const QString& replies)
    {
        try
        {
            run(replies);
        }
        catch (const std::runtime_error& error)
        {
            return QString::fromUtf8(error.what());
        }
        return QString{};
    };
    const QString late{"Unexpected data after the final Python result."};
    const QString invalid{"Python worker returned an invalid response."};
    check(failure(R"(print('{"value":1}'); print('{"value":2}'))") == late);
    check(failure(R"(print('{"value":1}'); print('{"preview":3}'))") == late);
    check(failure(R"(print('not JSON'); print('{"value":1}'))") == invalid);
    check(failure(R"(print('{"progress":"half"}'); print('{"value":1}'))") == invalid);
    check(failure(R"(print('{"value":1}'); sys.exit(7))") == "Python worker exited (exit code 7).");
    check(previews.size() == 1 && fractions.size() == 1);
}

void processTests()
{
    responseLifecycle();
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
