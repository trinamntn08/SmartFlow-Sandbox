#include "pythonOperation.h"
#include "processOperation.h"
#include <stdexcept>

namespace smartflow
{
Operation pythonOperation(QString interpreter, QString worker, QString moduleFile, QString function)
{
    const ProcessWorker python{interpreter, {"-I", "-X", "utf8", "-u", worker, moduleFile, function}};
    return [python](const Invocation& call) -> QJsonValue
    {
        const Object request{{"inputs", call.inputs}, {"params", call.params}, {"context", call.context}};
        QJsonValue terminal{QJsonValue::Undefined};
        const auto receive = [&](const Object& reply)
        {
            if (reply.contains("preview"))
                call.publish(reply.value("preview"));
            if (reply.contains("progress"))
                call.progress(reply.value("progress").toDouble());
            if (reply.contains("value"))
                terminal = reply.value("value");
        };
        const ProcessExit result{runProcess(python, request, call, receive)};
        if (result.state == ProcessExit::Cancelled)
            return {};
        if (result.state == ProcessExit::FailedToStart)
            throw std::runtime_error(
                QString("Could not start Python interpreter '%1': %2").arg(python.program, result.error).toStdString());
        if (!result.succeeded())
        {
            if (result.omittedErrorLine)
                throw std::runtime_error("Python worker error line omitted (exceeds 4096 bytes).");
            if (!result.error.isEmpty())
                throw std::runtime_error(result.error.toStdString());
            const QString status{result.state == ProcessExit::Crashed ? "crashed" : "exited"};
            throw std::runtime_error(
                QString("Python worker %1 (exit code %2).").arg(status).arg(result.exitCode).toStdString());
        }
        if (terminal.isUndefined())
            throw std::runtime_error("Python worker returned an invalid response.");
        return terminal;
    };
}
} // namespace smartflow
