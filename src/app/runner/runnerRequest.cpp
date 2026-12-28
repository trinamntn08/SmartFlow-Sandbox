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
void validateRequest(const Object& request)
{
    const bool graph{request.contains("graph")};
    const bool project{request.contains("project")};
    if (graph == project || (graph && !request["graph"].isObject()) || (project && !request["project"].isObject()))
        throw std::runtime_error("Request must provide exactly one graph or project object.");
    if (request.contains("graphId") && (!project || request["graphId"].toString().isEmpty()))
        throw std::runtime_error("graphId must be a nonempty string selecting a graph inside a project.");
    if (request.contains("steps") && !request["steps"].isArray())
        throw std::runtime_error("steps must be an array.");
    if (request.contains("context") && !request["context"].isObject())
        throw std::runtime_error("context must be an object.");
    if (request.contains("options") && !request["options"].isObject())
        throw std::runtime_error("options must be an object.");
    if (request.contains("interpreter") && request["interpreter"].toString().isEmpty())
        throw std::runtime_error("interpreter must be a nonempty string.");
}

Registry registryFor(const Object& request)
{
    Registry registry;
    demo::addNumberSteps(registry);
    for (const QJsonValue& stepValue : request["steps"].toArray())
    {
        const auto entry{stepValue.toObject()};
        if (!entry["step"].isObject())
            throw std::runtime_error("Each registration needs a step object.");
        runtime::addPython(registry, entry["step"].toObject(), entry["methods"].toArray(),
                           request["interpreter"].toString(runtime::python()));
    }
    // Image defaults fill in step types the host has not registered.
    demo::addImageSteps(registry);
    return registry;
}

Object graphFor(const Object& request)
{
    if (!request.contains("project"))
        return request["graph"].toObject();

    const auto id{request["graphId"].toString()};
    return Project{request["project"].toObject()}.workspaceData(id).graph();
}

ExecutionOptions optionsFor(const Object& requested)
{
    const auto mode{requested["mode"].toString(requested.contains("mode") ? "" : "sequential")};
    const double threads{requested["threads"].toDouble(1)};
    if ((mode != "sequential" && mode != "parallel") ||
        (requested.contains("threads") && !requested["threads"].isDouble()) || threads < 1 ||
        threads > runThreadLimit || threads != int(threads))
        throw std::runtime_error(
            QString("options need mode sequential or parallel and 1 to %1 threads.").arg(runThreadLimit).toStdString());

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
    if (std::ferror(stdin))
        throw std::runtime_error("Could not read the runner request.");
    QJsonParseError error;
    const auto document{QJsonDocument::fromJson(bytes, &error)};
    if (error.error != QJsonParseError::NoError)
        throw std::runtime_error(
            QString("Invalid request JSON at byte %1: %2").arg(error.offset).arg(error.errorString()).toStdString());
    if (!document.isObject())
        throw std::runtime_error("Request must be a JSON object.");
    return document.object();
}

Object executeRequest(const Object& request)
{
    validateRequest(request);
    const Object graph{graphFor(request)};
    const ExecutionOptions options{optionsFor(request["options"].toObject())};
    const Registry registry{registryFor(request)};
    const std::atomic_bool stop{false};
    return execute(graph, registry, request["context"].toObject(), stop, {}, nullptr, options);
}

void writeReport(const Object& report)
{
    const QByteArray output{QJsonDocument(report).toJson(QJsonDocument::Compact)};
    const std::size_t size{static_cast<std::size_t>(output.size())};
    if (std::fwrite(output.constData(), 1, size, stdout) != size || std::fflush(stdout) != 0)
        throw std::runtime_error("Could not write the runner report.");
}

void writeError(const std::exception& error)
{
    std::fprintf(stderr, "%s\n", error.what());
}
} // namespace smartflow::runner
