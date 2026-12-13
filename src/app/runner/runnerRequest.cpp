#include "runnerRequest.h"
#include "demo.h"
#include "imageDemo.h"
#include "runtime.h"
#include <smartflow/project.h>
#include <smartflow/runner.h>
#include <QJsonDocument>
#include <cstdio>
#include <stdexcept>

namespace smartflow::runner
{
namespace
{
Registry registryFor(const Object& request)
{
    Registry registry;
    demo::addNumberSteps(registry);
    for (const QJsonValue& stepValue : request["steps"].toArray())
    {
        const auto step{stepValue.toObject()};
        runtime::addPython(registry, step["contract"].toObject(), step["algorithms"].toArray(),
                           request["interpreter"].toString(runtime::python()));
    }
    // Image defaults fill in contracts the host has not registered.
    demo::addImageSteps(registry);
    return registry;
}

Object graphFor(const Object& request)
{
    if (!request.contains("project"))
        return request["graph"].toObject();

    const auto id{request["graphId"].toString()};
    if (request.contains("graphId") && id.isEmpty())
        throw std::runtime_error("graphId must name a graph in the project.");
    return Project{request["project"].toObject()}.workspaceData(id).graph();
}

ExecutionOptions optionsFor(const Object& requested)
{
    const auto mode{requested["mode"].toString(requested.contains("mode") ? "" : "sequential")};
    const double threads{requested["threads"].toDouble(1)};
    if ((mode != "sequential" && mode != "parallel") ||
        (requested.contains("threads") && !requested["threads"].isDouble()) || threads < 1 || threads > 64 ||
        threads != int(threads))
        throw std::runtime_error("options need mode sequential or parallel and 1 to 64 threads.");

    ExecutionOptions options;
    if (mode == "parallel")
        options.mode = ExecutionOptions::Parallel;
    options.maxThreads = int(threads);
    return options;
}
} // namespace

Object readRequest()
{
    QByteArray bytes;
    char chunk[4096];
    while (std::size_t bytesRead = std::fread(chunk, 1, sizeof(chunk), stdin))
        bytes.append(chunk, bytesRead);
    return QJsonDocument::fromJson(bytes).object();
}

Object executeRequest(const Object& request)
{
    const Registry registry{registryFor(request)};
    const Object graph{graphFor(request)};
    const ExecutionOptions options{optionsFor(request["options"].toObject())};
    const std::atomic_bool stop{false};
    return execute(graph, registry, request["context"].toObject(), stop, {}, nullptr, options);
}

void writeReport(const Object& report)
{
    const QByteArray output{QJsonDocument(report).toJson(QJsonDocument::Compact)};
    std::fwrite(output.constData(), 1, output.size(), stdout);
}

void writeError(const std::exception& error)
{
    std::fprintf(stderr, "%s\n", error.what());
}
} // namespace smartflow::runner
