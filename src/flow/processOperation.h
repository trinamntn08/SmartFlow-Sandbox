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
} // namespace smartflow
