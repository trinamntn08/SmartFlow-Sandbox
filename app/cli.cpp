#include "demo.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <cstdio>
using namespace smartflow;
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    try {
        QByteArray bytes;
        char chunk[4096];
        while (auto n = fread(chunk, 1, sizeof(chunk), stdin))
            bytes.append(chunk, n);
        auto request = QJsonDocument::fromJson(bytes).object();
        auto registry = demo::registry();
        for (auto v : request["steps"].toArray()) {
            auto s = v.toObject();
            demo::addPython(registry, s["contract"].toObject(), s["algorithms"].toArray(),
                            request["interpreter"].toString(demo::python()));
        }
        std::atomic_bool stop{false};
        auto result = execute(request["graph"].toObject(), registry, request["context"].toObject(), stop);
        auto output = QJsonDocument(result).toJson(QJsonDocument::Compact);
        fwrite(output.data(), 1, output.size(), stdout);
        return 0;
    } catch (const std::exception& e) {
        fprintf(stderr, "%s\n", e.what());
        return 2;
    }
}
