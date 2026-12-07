#include "demo.h"
#include <smartflow/runner.h>
#include <smartflow/project.h>
#include <QCoreApplication>
#include <QJsonDocument>
#include <cstdio>
#include <stdexcept>
using namespace smartflow;

int main(int argc, char** argv)
{
    QCoreApplication app{argc, argv};
    try
    {
        // Read one JSON request from the Python host through standard input.
        QByteArray bytes;
        char chunk[4096];
        while (size_t bytesRead = fread(chunk, 1, sizeof(chunk), stdin))
            bytes.append(chunk, bytesRead);
        const Object request{QJsonDocument::fromJson(bytes).object()}; // const: operator[] must not insert
        // The host's registered Python functions augment the built-in demo operations.
        Registry registry{demo::registry()};
        for (auto stepValue : request["steps"].toArray())
        {
            auto step{stepValue.toObject()};
            demo::addPython(registry, step["contract"].toObject(), step["algorithms"].toArray(),
                            request["interpreter"].toString(demo::python()));
        }
        demo::addImageSteps(registry);
        // A project may choose a graph; a graph request runs directly.
        auto graph{request["graph"].toObject()};
        if (request.contains("project"))
        {
            auto id{request["graphId"].toString()};
            if (request.contains("graphId") && id.isEmpty())
                throw std::runtime_error("graphId must name a graph in the project.");
            graph = Project{request["project"].toObject()}.workspaceData(id).graph();
        }
        // Validate the requested scheduling settings before invoking the shared runner.
        std::atomic_bool stop{false};
        const auto requested{request["options"].toObject()};
        ExecutionOptions options;
        auto mode{requested["mode"].toString(requested.contains("mode") ? "" : "sequential")};
        double threads{requested["threads"].toDouble(1)};
        if ((mode != "sequential" && mode != "parallel") ||
            (requested.contains("threads") && !requested["threads"].isDouble()) || threads < 1 || threads > 64 ||
            threads != int(threads))
            throw std::runtime_error("options need mode sequential or parallel and 1 to 64 threads.");
        if (mode == "parallel")
            options.mode = ExecutionOptions::Parallel;
        options.maxThreads = int(threads);
        // Return the run report as JSON; errors use stderr and a nonzero exit code.
        Object result{execute(graph, registry, request["context"].toObject(), stop, {}, nullptr, options)};
        QByteArray output{QJsonDocument(result).toJson(QJsonDocument::Compact)};
        fwrite(output.data(), 1, output.size(), stdout);
        return 0;
    }
    catch (const std::exception& error)
    {
        fprintf(stderr, "%s\n", error.what());
        return 2;
    }
}
