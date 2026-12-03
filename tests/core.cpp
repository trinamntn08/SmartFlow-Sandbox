#include <smartflow/Flow.h>
#include <stdexcept>
using namespace smartflow;
static void check(bool b) {
    if (!b)
        throw std::runtime_error("Core invariant failed");
}
int main() {
    Registry r;
    auto descriptor = ref("count");
    descriptor["output"] = Object{{"port", "n"}, {"schema", "number"}};
    auto alg = ref("add");
    int count = 0;
    r.add({descriptor, {{alg, [&](const Invocation& c) {
                             ++count;
                             c.publish(2);
                             return 3;
                         }}}});
    auto node = Object{{"id", "first"}, {"contract", ref("count")}, {"algorithm", alg}, {"params", Object{}}};
    Object graph{{"schemaVersion", 1}, {"id", "test"}, {"nodes", Array{node}}, {"edges", Array{}}};
    check(validate(graph, r).isEmpty());
    auto w = workspaceFor(graph);
    check(readWorkspace(w) == w);
    Cache cache;
    std::atomic_bool stop{false};
    int previews = 0;
    auto run = execute(
        graph, r, {}, stop,
        [&](Object snap) {
            if (snap["nodes"].toObject()["first"].toObject().contains("preview"))
                ++previews;
        },
        &cache);
    check(previews == 1 && run["outputs"].toObject()["first"] == 3);
    check(execute(graph, r, {}, stop, {}, &cache)["nodes"].toObject()["first"].toObject()["status"] ==
              "reused" &&
          count == 1);
    // A provisional producer value can feed a lightweight preview; the batch operation gets the terminal
    // value.
    auto consumer = ref("sink");
    consumer["inputs"] = Object{{"x", "number"}};
    consumer["output"] = Object{{"port", "out"}, {"schema", "number"}};
    r.add({consumer,
           {{alg, [](const Invocation& c) { return c.inputs.value("x").toInt() * 2; },
             [](const Invocation& c) { return c.inputs.value("x").toInt() * 2; }}}});
    auto sink = node;
    sink["id"] = "second";
    sink["contract"] = consumer;
    auto wired = graph;
    wired["nodes"] = Array{node, sink};
    wired["edges"] = Array{Object{{"from", endpoint("first", "n")}, {"to", endpoint("second", "x")}}};
    check(validate(wired, r).isEmpty());
    bool sawPreview = false;
    auto completed = execute(wired, r, {}, stop, [&](Object snap) {
        sawPreview |= snap.value("nodes").toObject().value("second").toObject().value("preview") == 4;
    });
    check(sawPreview && completed.value("outputs").toObject().value("second") == 6);
    check(!wireIssue(wired, r, endpoint("second", "out"), endpoint("second", "x")).isEmpty());
    check(!wireIssue(wired, r, endpoint("first", "wrong"), endpoint("second", "x")).isEmpty());
    node["contract"] = ref("missing");
    graph["nodes"] = Array{node};
    check(!validate(graph, r).isEmpty());
    check(execute(graph, r, {}, stop)["phase"] == "failed");
}
