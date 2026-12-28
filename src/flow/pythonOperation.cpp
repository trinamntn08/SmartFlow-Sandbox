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
            throw std::runtime_error(
                QString("Could not start Python interpreter '%1': %2").arg(interpreter, child.errorString()).toStdString());
        child.write(QJsonDocument(Object{{"inputs", call.inputs}, {"params", call.params}, {"context", call.context}})
                        .toJson(QJsonDocument::Compact));
        child.closeWriteChannel();
        QJsonValue terminal{QJsonValue::Undefined};
        QByteArray stderrTail;
        bool startsMidLine{false};
        const auto drainStderr{[&]
                               {
                                   constexpr qsizetype stderrLimit{4096};
                                   stderrTail += child.readAllStandardError();
                                   if (stderrTail.size() <= stderrLimit)
                                       return;
                                   startsMidLine = stderrTail.at(stderrTail.size() - stderrLimit - 1) != '\n';
                                   stderrTail = stderrTail.last(stderrLimit);
                               }};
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
            drainStderr();
            receive();
        }
        drainStderr();
        if (child.exitStatus() != QProcess::NormalExit || child.exitCode() != 0)
        {
            // A partial line can lose a secret's label or half a home path before the log can mask it.
            if (startsMidLine)
            {
                const qsizetype end{stderrTail.indexOf('\n')};
                if (end < 0 || stderrTail.sliced(end + 1).trimmed().isEmpty())
                    throw std::runtime_error("Python worker error line omitted (exceeds 4096 bytes).");
                stderrTail.remove(0, end + 1);
            }
            const QString reason{QString::fromUtf8(stderrTail).trimmed()};
            if (!reason.isEmpty())
                throw std::runtime_error(reason.toStdString());
            const QString status{child.exitStatus() == QProcess::CrashExit ? "crashed" : "exited"};
            throw std::runtime_error(
                QString("Python worker %1 (exit code %2).").arg(status).arg(child.exitCode()).toStdString());
        }
        receive();
        if (terminal.isUndefined())
            throw std::runtime_error("Python worker returned an invalid response.");
        return terminal;
    };
}
} // namespace smartflow
