#pragma once
#include "stepRegistry.h"

namespace smartflow
{
// Use only trusted host registrations for the program and arguments. Put graph data in the JSON request.
struct ProcessWorker
{
    QString program;
    QStringList arguments;
    // The worker must wait for stdin before starting children. Unsupported platforms reject this option.
    bool windowsJob{false};
};

struct ProcessExit
{
    enum State
    {
        Exited,
        Crashed,
        Cancelled,
        FailedToStart
    } state;

    int exitCode{-1};
    QString error{}; // start error or up to the last 4096 bytes of complete stderr lines
    bool omittedErrorLine{false};

    bool succeeded() const
    {
        return state == Exited && exitCode == 0;
    }
};

// Write one UTF-8 request and deliver stdout objects in order, including a final line without a newline.
// The adapter interprets events and terminal results. The caller must check the exit before accepting a result.
ProcessExit runProcess(const ProcessWorker& worker, const Object& request, const Invocation& call,
                       const std::function<void(const Object&)>& receive);

/// @brief One terminal object identified by a key, preceded by zero or more progress and preview events.
struct ProcessProtocol
{
    QString terminalKey;
    QString invalidUpdate;
    QString afterTerminal;
    std::function<QString(const ProcessExit&, const Object&)> failure;
    bool combinedEvents{false}; // deliver preview and progress even when sent alongside a result
};

// Return the complete terminal object on success, or an empty object on cancellation. A missing terminal
// or unsuccessful exit raises the protocol's failure diagnostic. No update may follow the terminal.
Object runProcessResult(const ProcessWorker& worker, const Object& request, const Invocation& call,
                        const ProcessProtocol& protocol);
} // namespace smartflow
