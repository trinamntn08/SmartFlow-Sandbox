#include "pythonOperation.h"
#include "processOperation.h"

namespace smartflow
{
Operation pythonOperation(QString interpreter, QString worker, QString moduleFile, QString function)
{
    const ProcessWorker python{interpreter, {"-I", "-X", "utf8", "-u", worker, moduleFile, function}};
    return [python](const Invocation& call) -> QJsonValue
    {
        const Object request{{"inputs", call.inputs}, {"params", call.params}, {"context", call.context}};
        const auto failure = [&](const ProcessExit& result, const Object&) -> QString
        {
            if (result.state == ProcessExit::FailedToStart)
                return QString("Could not start Python interpreter '%1': %2").arg(python.program, result.error);
            if (result.succeeded())
                return "Python worker returned an invalid response.";
            if (result.omittedErrorLine)
                return "Python worker error line omitted (exceeds 4096 bytes).";
            if (!result.error.isEmpty())
                return result.error;
            const QString status{result.state == ProcessExit::Crashed ? "crashed" : "exited"};
            return QString("Python worker %1 (exit code %2).").arg(status).arg(result.exitCode);
        };
        const ProcessProtocol protocol{"value", "Python worker returned an invalid response.",
                                       "Unexpected data after the final Python result.", failure, true};
        const Object result{runProcessResult(python, request, call, protocol)};
        return result.isEmpty() ? QJsonValue{} : result.value("value");
    };
}
} // namespace smartflow
