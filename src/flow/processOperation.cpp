#include "processOperation.h"
#include <QJsonDocument>
#include <QProcess>
#include <stdexcept>
#ifdef Q_OS_WIN
#include <memory>
#include <windows.h>
#endif

namespace smartflow
{
#ifdef Q_OS_WIN
using Handle = std::unique_ptr<void, decltype(&CloseHandle)>;

// Assign the worker before writing the request that allows it to spawn children.
static Handle protectTree(const QProcess& child)
{
    Handle job{CreateJobObjectW(nullptr, nullptr), CloseHandle};
    Handle process{OpenProcess(PROCESS_SET_QUOTA | PROCESS_TERMINATE, FALSE, DWORD(child.processId())), CloseHandle};
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!job || !process ||
        !SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limits, sizeof(limits)) ||
        !AssignProcessToJobObject(job.get(), process.get()))
        throw std::runtime_error("Could not start the worker with process tree cancellation support.");
    return job;
}
#endif

ProcessExit runProcess(const ProcessWorker& worker, const Object& request, const Invocation& call,
                       const std::function<void(const Object&)>& receive)
{
    const auto cancelled = [&] { return call.cancelled && call.cancelled(); };
    if (cancelled())
        return {ProcessExit::Cancelled};
#ifndef Q_OS_WIN
    if (worker.windowsJob)
        throw std::runtime_error("Worker job objects require Windows.");
#endif
    QProcess child;
    child.start(worker.program, worker.arguments);
    if (!child.waitForStarted())
        return {ProcessExit::FailedToStart, -1, child.errorString()};
#ifdef Q_OS_WIN
    const Handle job{worker.windowsJob ? protectTree(child) : Handle{nullptr, CloseHandle}};
#endif
    child.write(QJsonDocument(request).toJson(QJsonDocument::Compact));
    child.closeWriteChannel();

    const auto stop = [&]
    {
        if (child.state() == QProcess::NotRunning)
            return;
#ifdef Q_OS_WIN
        if (job)
            TerminateJobObject(job.get(), 1);
        else
#endif
            child.kill();
        child.waitForFinished();
    };
    QByteArray stderrTail;
    bool startsMidLine{false};
    do
    {
        if (cancelled())
        {
            stop();
            return {ProcessExit::Cancelled};
        }
        child.waitForFinished(15);
        constexpr qsizetype stderrLimit{4096};
        stderrTail += child.readAllStandardError();
        if (stderrTail.size() > stderrLimit)
        {
            startsMidLine = stderrTail.at(stderrTail.size() - stderrLimit - 1) != '\n';
            stderrTail = stderrTail.last(stderrLimit);
        }
        while (child.canReadLine() || (child.state() == QProcess::NotRunning && child.bytesAvailable()))
        {
            if (cancelled())
                break;
            try
            {
                receive(QJsonDocument::fromJson(child.readLine()).object());
            }
            catch (...)
            {
                stop();
                throw;
            }
        }
    } while (child.state() != QProcess::NotRunning);
    if (cancelled())
        return {ProcessExit::Cancelled};

    ProcessExit result{child.exitStatus() == QProcess::CrashExit ? ProcessExit::Crashed : ProcessExit::Exited,
                       child.exitCode()};
    if (result.succeeded())
        return result;
    // A partial line can lose a secret's label or half a home path before the log can mask it.
    if (startsMidLine)
    {
        const qsizetype end{stderrTail.indexOf('\n')};
        if (end < 0 || stderrTail.sliced(end + 1).trimmed().isEmpty())
        {
            result.omittedErrorLine = true;
            return result;
        }
        stderrTail.remove(0, end + 1);
    }
    result.error = QString::fromUtf8(stderrTail).trimmed();
    return result;
}

Object runProcessResult(const ProcessWorker& worker, const Object& request, const Invocation& call,
                        const ProcessProtocol& protocol)
{
    if (protocol.terminalKey.isEmpty() || !protocol.failure)
        throw std::invalid_argument("A process protocol requires a terminal key and a failure diagnostic.");
    Object terminal;
    const auto receive = [&](const Object& event)
    {
        if (!terminal.isEmpty())
            throw std::runtime_error(protocol.afterTerminal.toStdString());
        const bool final{event.contains(protocol.terminalKey)};
        const bool preview{event.contains("preview")};
        const bool progress{event.contains("progress")};
        if ((!final && !preview && !progress) || (progress && !event.value("progress").isDouble()))
            throw std::runtime_error(protocol.invalidUpdate.toStdString());
        if (final)
            terminal = event;
        if (final && !protocol.combinedEvents)
            return;
        if (preview && (!progress || protocol.combinedEvents) && call.publish)
            call.publish(event.value("preview"));
        if (progress && call.progress)
            call.progress(event.value("progress").toDouble());
    };
    const ProcessExit result{runProcess(worker, request, call, receive)};
    if (result.state == ProcessExit::Cancelled)
        return {};
    if (!result.succeeded() || terminal.isEmpty())
        throw std::runtime_error(protocol.failure(result, terminal).toStdString());
    return terminal;
}
} // namespace smartflow
