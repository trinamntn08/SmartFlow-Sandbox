#include "demo.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <cstdio>
#include <stdexcept>
using namespace smartflow;

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    try
    {
        QByteArray bytes;
        char chunk[4096];
        while (auto n = fread(chunk, 1, sizeof(chunk), stdin))
            bytes.append(chunk, n);
        const auto request = QJsonDocument::fromJson(bytes).object(); // const: operator[] must not insert
        auto registry = demo::registry();
        for (auto v : request["steps"].toArray())
        {
            auto s = v.toObject();
            demo::addPython(registry, s["contract"].toObject(), s["algorithms"].toArray(),
                            request["interpreter"].toString(demo::python()));
        }
        demo::addImageSteps(registry);
        auto graph = request["graph"].toObject();
        if (request.contains("project"))
        {
            auto id = request["graphId"].toString();
            if (request.contains("graphId") && id.isEmpty())
                throw std::runtime_error("graphId must name a graph in the project.");
            graph = workspaceOf(readProject(request["project"].toObject()), id).value("graph").toObject();
        }
        std::atomic_bool stop{false};
        const auto requested = request["options"].toObject();
        ExecutionOptions options;
        auto mode = requested["mode"].toString(requested.contains("mode") ? "" : "sequential");
        double threads = requested["threads"].toDouble(1);
        if ((mode != "sequential" && mode != "parallel") ||
            (requested.contains("threads") && !requested["threads"].isDouble()) || threads < 1 || threads > 64 ||
            threads != int(threads))
            throw std::runtime_error("options need mode sequential or parallel and 1 to 64 threads.");
        if (mode == "parallel")
            options.mode = ExecutionOptions::Parallel;
        options.maxThreads = int(threads);
        auto result = execute(graph, registry, request["context"].toObject(), stop, {}, nullptr, options);
        auto output = QJsonDocument(result).toJson(QJsonDocument::Compact);
        fwrite(output.data(), 1, output.size(), stdout);
        return 0;
    }
    catch (const std::exception& e)
    {
        fprintf(stderr, "%s\n", e.what());
        return 2;
    }
}
