#pragma once
#include <smartflow/stepRegistry.h>
#include <cstdio>
#include <stdexcept>

// The areas of the test program. Each one throws at its first failed check.
void graphTests();
void projectTests();
void registryTests();
void processTests();
void planAndCacheTests();
void schedulingTests();
void componentTests();

inline void checkAt(bool b, const char* file, int line)
{
    if (!b)
    {
        std::fprintf(stderr, "Core invariant failed at %s:%d\n", file, line);
        throw std::runtime_error("Core invariant failed");
    }
}

#define check(...) checkAt((__VA_ARGS__), __FILE__, __LINE__)

template <typename F> bool throws(F action)
{
    try
    {
        action();
    }
    catch (const std::exception&)
    {
        return true;
    }
    return false;
}

// A method without a title or parameters.
inline smartflow::Method plainMethod(QString id, smartflow::Operation run, smartflow::Operation preview = {})
{
    return {id, {}, {}, run, preview};
}

inline smartflow::Method reentrantMethod(QString id, smartflow::Operation run, smartflow::Operation preview = {})
{
    smartflow::Method method{plainMethod(id, run, preview)};
    method.execution.reentrant = true;
    return method;
}

// The entry of a node or step in a run report.
inline smartflow::Object status(const smartflow::Object& run, QString node)
{
    return run["nodes"].toObject()[node].toObject();
}

// The report without the fields that differ from run to run.
inline smartflow::Object stableReport(smartflow::Object run)
{
    run.remove("id");
    run.remove("elapsedMs");
    auto nodes{run.value("nodes").toObject()};
    for (const QString& id : nodes.keys())
    {
        auto entry{nodes.value(id).toObject()};
        for (const char* timing : {"readyMs", "startedMs", "finishedMs"})
            entry.remove(timing);
        nodes[id] = entry;
    }
    run["nodes"] = nodes;
    return run;
}
