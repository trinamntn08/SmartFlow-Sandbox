#include "pythonOperation.h"
#include <QJsonDocument>
#include <QProcess>
#include <stdexcept>

namespace smartflow
{
Operation pythonOperation(QString interpreter, QString worker, QString moduleFile, QString function)
{
    return [=](const Invocation& call) -> QJsonValue
    {
        // Launch the trusted registered function in a worker and send its invocation as JSON.
        QProcess child;
        child.setProgram(interpreter);
        child.setArguments({"-I", "-X", "utf8", "-u", worker, moduleFile, function});
        child.start();
        if (!child.waitForStarted())
            throw std::runtime_error(child.errorString().toStdString());
        child.write(QJsonDocument(Object{{"inputs", call.inputs}, {"params", call.params}, {"context", call.context}})
                        .toJson(QJsonDocument::Compact));
        child.closeWriteChannel();
        QJsonValue terminal{QJsonValue::Undefined};
        // Dispatch provisional events as they arrive and retain the final settled value.
        auto receive{[&]
                     {
                         while (child.canReadLine())
                         {
                             QByteArray line{child.readLine()};
                             Object reply{QJsonDocument::fromJson(line).object()};
                             if (reply.contains("preview"))
                                 call.publish(reply.value("preview"));
                             if (reply.contains("progress"))
                                 call.progress(reply.value("progress").toDouble());
                             if (reply.contains("value"))
                                 terminal = reply.value("value");
                         }
                     }};
        // Poll cancellation while waiting so the child does not outlive a cancelled operation.
        while (child.state() != QProcess::NotRunning && !child.waitForFinished(15))
        {
            if (call.cancelled())
            {
                child.kill();
                child.waitForFinished();
                return {};
            }
            receive();
        }
        if (child.exitStatus() != QProcess::NormalExit || child.exitCode() != 0)
            throw std::runtime_error(child.readAllStandardError().right(4096).toStdString());
        receive();
        if (terminal.isUndefined())
            throw std::runtime_error("Python worker returned an invalid response.");
        return terminal;
    };
}
} // namespace smartflow
