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
        const auto drainStderr{[&]
                               {
                                   constexpr qsizetype stderrLimit{4096};
                                   const QByteArray bytes{child.readAllStandardError()};
                                   if (bytes.size() >= stderrLimit)
                                       stderrTail = bytes.last(stderrLimit);
                                   else
                                   {
                                       const qsizetype excess{stderrTail.size() + bytes.size() - stderrLimit};
                                       if (excess > 0)
                                           stderrTail.remove(0, excess);
                                       stderrTail.append(bytes);
                                   }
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
            // A clipped tail may start with continuation bytes from a split UTF-8 character.
            qsizetype start{0};
            while (start < stderrTail.size() && (static_cast<unsigned char>(stderrTail.at(start)) & 0xC0) == 0x80)
                ++start;
            const QString reason{QString::fromUtf8(stderrTail.sliced(start)).trimmed()};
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
