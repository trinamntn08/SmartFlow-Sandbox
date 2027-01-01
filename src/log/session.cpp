#include "session.h"
#include "logWriter.h"
#include "redaction.h"
#include <QDir>
#include <QList>
#include <QScopedValueRollback>
#include <QThread>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace smartflow::log
{
namespace
{
constexpr std::chrono::seconds fatalFlushTime{2};

/// @brief Cleans each event, then hands it to the writer and the observer.
class Recorder
{
  public:
    explicit Recorder(SessionOptions sessionOptions)
        : options{std::move(sessionOptions)}, redactor{formsOfFolder(QDir::homePath())}, writer{options}
    {
    }

    void record(Event event)
    {
        event.thread = quint64(quintptr(QThread::currentThreadId()));
        event.category = redactor.text(event.category, options.limits.messageLength);
        event.message = redactor.text(event.message, options.limits.messageLength);
        event.details = redactor.text(event.details, options.limits.detailsLength);
        event.fields = redactor.fields(event.fields, options.limits.messageLength);
        writer.add(event);
        if (!options.observer)
            return;
        try
        {
            options.observer(event);
        }
        catch (...)
        {
            // The event is already recorded, and the code that logs must not fail because of an observer.
        }
    }

  private:
    const SessionOptions options;
    const Redactor redactor;

  public:
    LogWriter writer;
};

/// @brief The running session, and the calls from any thread that still use it.
struct Running
{
    std::mutex mutex;
    std::condition_variable idle;
    Recorder* recorder{nullptr};
    int calls{0};

    // What each session found when it installed handleMessage(), the newest last. There can be several: a handler that
    // was installed later stays after its session and still calls handleMessage(). The next session installs it again
    // in front of that handler, so a message comes here twice and goes on to another handler each time.
    QList<QtMessageHandler> nextHandlers;
};

// Never destroyed, because a thread can still log while the process ends.
Running& running()
{
    static Running& state{*new Running};
    return state;
}

/// @brief Keeps the session alive during one call. Without a session, or inside of another call, recorder is null.
class Call
{
  public:
    Call()
    {
        Running& state{running()};
        const std::lock_guard guard{state.mutex};
        nextHandlers = state.nextHandlers;
        if (insideLog || !state.recorder)
            return;
        recorder = state.recorder;
        ++state.calls;
        insideLog = true;
    }

    ~Call()
    {
        if (!recorder)
            return;
        insideLog = false;
        Running& state{running()};
        const std::lock_guard guard{state.mutex};
        if (--state.calls == 0)
            state.idle.notify_all();
    }

    Q_DISABLE_COPY_MOVE(Call)

    Recorder* recorder{nullptr};
    QList<QtMessageHandler> nextHandlers;
};

Level levelOf(QtMsgType type)
{
    switch (type)
    {
    case QtDebugMsg:
        return Level::Debug;
    case QtInfoMsg:
        return Level::Info;
    case QtWarningMsg:
        return Level::Warning;
    case QtCriticalMsg:
        return Level::Error;
    case QtFatalMsg:
        return Level::Fatal;
    }
    return Level::Info;
}

void recordMessage(Recorder& recorder, QtMsgType type, const QMessageLogContext& context, const QString& message)
{
    Event event;
    event.level = levelOf(type);
    event.category = QString::fromUtf8(context.category);
    event.message = message;
    event.file = QString::fromUtf8(context.file).replace('\\', '/').section('/', -1);
    event.line = context.line;
    event.function = QString::fromUtf8(context.function);
    recorder.record(std::move(event));
    if (type == QtFatalMsg)
        recorder.writer.flush(fatalFlushTime);
}

void handleMessage(QtMsgType type, const QMessageLogContext& context, const QString& message)
{
    // How many calls for the same message are still running in this thread, because a next handler passed it back.
    thread_local int runningCalls{0};
    QtMessageHandler nextHandler{nullptr};
    {
        const Call call;
        if (runningCalls >= call.nextHandlers.size()) // two handlers that call each other would never end
            return;
        nextHandler = call.nextHandlers[call.nextHandlers.size() - 1 - runningCalls];
        if (call.recorder && runningCalls == 0)
            recordMessage(*call.recorder, type, context, message);
    }
    {
        const QScopedValueRollback<int> guard{runningCalls, runningCalls + 1};
        nextHandler(type, context, message);
    }
    // Qt would end the process next. On Windows it does that in a way that leaves no crash dump.
    if (type == QtFatalMsg && runningCalls == 0)
        std::abort();
}

void requireNoSession(const Running& state)
{
    if (state.recorder)
        throw std::logic_error{"A log session is already running in this process."};
}
} // namespace

struct Session::Private
{
    explicit Private(SessionOptions options) : recorder{std::move(options)} {}

    Recorder recorder;
};

Session::Session(SessionOptions options)
{
    Running& state{running()};
    {
        const std::lock_guard guard{state.mutex};
        requireNoSession(state);
    }
    d = std::make_unique<Private>(std::move(options));
    const std::lock_guard guard{state.mutex};
    requireNoSession(state); // another thread can have started one in the meantime
    state.recorder = &d->recorder;
    const QtMessageHandler before{qInstallMessageHandler(handleMessage)};
    if (before != handleMessage) // else a later handler was removed by putting back what it had found
        state.nextHandlers.append(before);
}

Session::~Session()
{
    Running& state{running()};
    std::unique_lock guard{state.mutex};
    const QtMessageHandler current{qInstallMessageHandler(state.nextHandlers.last())};
    if (current != handleMessage)
        qInstallMessageHandler(current);    // it was installed later, and its owner removes it
    else if (state.nextHandlers.size() > 1) // one stays for a thread that is just about to call handleMessage()
        state.nextHandlers.removeLast();
    state.recorder = nullptr;
    // Calls that already have the session end first, together with their observer. New ones no longer get it.
    state.idle.wait(guard, [&state] { return state.calls == 0; });
}

bool Session::flush(std::chrono::milliseconds timeout)
{
    return d->recorder.writer.flush(timeout);
}

QString Session::currentFile() const
{
    return d->recorder.writer.currentFile();
}

QString Session::tailFile() const
{
    return d->recorder.writer.tailFile();
}

void write(Level level, const QString& category, const QString& message, const QString& details,
           const QJsonObject& fields)
{
    const Call call;
    if (!call.recorder)
        return;
    Event event;
    event.level = level;
    event.category = category;
    event.message = message;
    event.details = details;
    event.fields = fields;
    call.recorder->record(std::move(event));
}
} // namespace smartflow::log
