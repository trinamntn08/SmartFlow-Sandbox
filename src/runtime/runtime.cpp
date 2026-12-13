#include "runtime.h"
#include <smartflow/pythonOperation.h>
#include <QCoreApplication>
#include <QDir>
#include <utility>

using namespace smartflow;

namespace runtime
{
QString prefix()
{
    return QDir::cleanPath(QCoreApplication::applicationDirPath() + "/..");
}

QString python()
{
    return prefix() + "/libexec/python/python.exe";
}

QString worker()
{
    return prefix() + "/python/smartflow/worker.py";
}

void addPython(Registry& registry, const Object& descriptor, const Array& algorithms, QString interpreter)
{
    // Turn the host's trusted module and function registrations into native operations.
    Step step{descriptor, {}};
    for (const QJsonValue& algorithmValue : algorithms)
    {
        const auto algorithm{algorithmValue.toObject()};
        step.algorithms.append(
            {algorithm["descriptor"].toObject(),
             pythonOperation(interpreter, worker(), algorithm["module"].toString(), algorithm["function"].toString())});
    }
    registry.add(std::move(step));
}
} // namespace runtime
