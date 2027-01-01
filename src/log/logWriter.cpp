#include "logWriter.h"
#include "logCleanup.h"
#include <QCoreApplication>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSysInfo>
#include <algorithm>
#include <utility>

namespace smartflow::log
{
namespace
{
constexpr std::chrono::seconds longestStart{2};
constexpr qint64 blockBytes{64 * 1024};

QByteArray sessionLine(QJsonObject line)
{
    line.insert("time", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    return QJsonDocument{line}.toJson(QJsonDocument::Compact) + '\n';
}

// A later change of the working directory must not split the session.
SessionOptions withAbsoluteDirectory(SessionOptions options)
{
    if (!options.directory.isEmpty())
        options.directory = QDir{options.directory}.absolutePath();
    return options;
}
} // namespace

thread_local bool insideLog{false};

LogWriter::LogWriter(const SessionOptions& sessionOptions)
    : options{withAbsoluteDirectory(sessionOptions)}, thread{[this] { run(); }}
{
    std::unique_lock guard{mutex};
    progress.wait_for(guard, longestStart, [this] { return isStarted; });
}

LogWriter::~LogWriter()
{
    {
        const std::lock_guard guard{mutex};
        isStopping = true;
    }
    wake.notify_one();
    thread.join();
}

void LogWriter::add(Event& event)
{
    const std::lock_guard guard{mutex};
    enqueue(event);
    if (!filePath.isEmpty())
        wake.notify_one();
}

void LogWriter::enqueue(Event& event)
{
    event.sequence = ++lastSequence;
    event.time = QDateTime::currentDateTimeUtc();
    QByteArray text{toJsonLine(event)};
    if (tail)
        tail->append(text);
    const bool isImportant{event.level >= Level::Warning};
    if (!makeRoom(text.size(), isImportant))
    {
        ++dropped;
        return;
    }
    ++waitingEvents;
    waitingBytes += text.size();
    if (isImportant)
        high.push_back({event.sequence, std::move(text)});
    else
        low.push_back({event.sequence, std::move(text)});
}

bool LogWriter::makeRoom(qsizetype bytes, bool isImportant)
{
    const LogLimits& limits{options.limits};
    if (bytes > limits.queuedBytes)
        return false;
    const qsizetype places{limits.queuedEvents + (isImportant ? limits.reservedForWarnings : 0)};
    const auto isFull{[&] { return waitingEvents >= places || waitingBytes + bytes > limits.queuedBytes; }};
    while (isImportant && isFull() && !low.empty())
    {
        --waitingEvents;
        waitingBytes -= low.front().text.size();
        low.pop_front();
        ++dropped;
    }
    return !isFull();
}

void LogWriter::reportDropped()
{
    const qint64 count{dropped - droppedReported};
    // Half of the queue is free again, so this does not repeat for each block while the disk is too slow.
    if (count == 0 || waitingEvents > options.limits.queuedEvents / 2 || waitingBytes > options.limits.queuedBytes / 2)
        return;
    droppedReported = dropped;
    Event event;
    event.level = Level::Warning;
    event.category = "log";
    event.message = QString{"%1 messages are missing here because the log file could not keep up."}.arg(count);
    event.fields = {{"dropped", count}};
    enqueue(event);
}

bool LogWriter::flush(std::chrono::milliseconds timeout)
{
    std::unique_lock guard{mutex};
    const quint64 target{lastSequence};
    const auto isWritten{[&] { return waitingEvents == 0 || writtenSequence >= target; }};
    progress.wait_for(guard, timeout, [&] { return filePath.isEmpty() || isWritten(); });
    return !filePath.isEmpty() && isWritten();
}

QString LogWriter::currentFile() const
{
    const std::lock_guard guard{mutex};
    return filePath;
}

QString LogWriter::tailFile() const
{
    const std::lock_guard guard{mutex};
    return tail ? path + ".tail" : QString{};
}

void LogWriter::run()
{
    insideLog = true;
    bool works{openFiles()};
    {
        const std::lock_guard guard{mutex};
        isStarted = true;
    }
    progress.notify_all();
    cleanLogFolder(options.directory, options.application, options.limits);

    bool isLast{false};
    while (!isLast)
    {
        {
            std::unique_lock guard{mutex};
            if (works)
                wake.wait(guard, [this] { return isStopping || !low.empty() || !high.empty(); });
            else
                wake.wait_for(guard, options.limits.retryInterval, [this] { return isStopping; });
            isLast = isStopping;
        }
        works = writeQueue();
    }
    if (works)
        file.write(sessionLine({{"session", "end"}, {"dropped", dropped}}));
    file.close();
}

bool LogWriter::openFiles()
{
    if (!QDir{}.mkpath(options.directory))
        return false;
    if (!lock)
    {
        // On Windows, Qt keeps a lock file open when it cannot write to it, so each attempt needs a new name.
        const QString newPath{QDir{options.directory}.filePath(newSessionName(options.application))};
        auto newLock{std::make_unique<QLockFile>(newPath + ".lock")};
        if (!newLock->tryLock(0))
            return false;
        const std::lock_guard guard{mutex};
        path = newPath;
        lock = std::move(newLock);
    }
    if (!tail)
    {
        auto newTail{std::make_unique<LogTail>(path + ".tail", options.limits.tailBytes)};
        const std::lock_guard guard{mutex};
        if (newTail->isOpen())
            tail = std::move(newTail);
    }
    return openPart();
}

bool LogWriter::openPart()
{
    file.close();
    const int part{parts.isEmpty() ? 1 : parts.last() + 1};
    const QByteArray header{sessionLine({{"session", "start"},
                                         {"application", options.application},
                                         {"version", options.version},
                                         {"process", QCoreApplication::applicationPid()},
                                         {"part", part},
                                         {"qt", qVersion()},
                                         {"system", QSysInfo::prettyProductName()}})};
    file.setFileName(partPath(part));
    // Without a buffer, a line is safe from a crash of this process as soon as it is written.
    if (!file.open(QIODevice::WriteOnly | QIODevice::Unbuffered))
    {
        setCurrentFile({});
        return false;
    }
    parts.append(part);
    headerSize = header.size();
    fileSize = headerSize;
    if (file.write(header) != headerSize)
    {
        closeFailedPart();
        return false;
    }
    setCurrentFile(file.fileName());

    // Part 1 shows how the session started, and the last part is the new one. A part that cannot be removed, because
    // another program has it open, is tried again when the next part starts.
    const qsizetype most{std::max(2, options.limits.partsPerSession)};
    qsizetype oldest{1};
    while (parts.size() > most && oldest < parts.size() - 1)
    {
        const QString oldPath{partPath(parts[oldest])};
        if (QFile::remove(oldPath) || !QFile::exists(oldPath))
            parts.removeAt(oldest);
        else
            ++oldest;
    }
    return true;
}

bool LogWriter::writeQueue()
{
    const qint64 partBytes{options.limits.partBytes};
    while (true)
    {
        if (!file.isOpen() && !openFiles())
            return false;
        if (block.events == 0)
            takeBlock(std::min(blockBytes, partBytes - headerSize));
        if (block.events == 0)
            return true;
        if (fileSize > headerSize && fileSize + block.text.size() > partBytes && !openPart())
            return false;
        if (file.write(block.text) != block.text.size())
        {
            closeFailedPart();
            return false;
        }
        fileSize += block.text.size();
        {
            const std::lock_guard guard{mutex};
            waitingEvents -= block.events;
            waitingBytes -= block.text.size();
            writtenSequence = block.lastSequence;
            reportDropped();
        }
        progress.notify_all();
        block = {};
    }
}

// Takes the oldest lines, up to a size but at least one.
void LogWriter::takeBlock(qint64 maxBytes)
{
    const std::lock_guard guard{mutex};
    while (!low.empty() || !high.empty())
    {
        const bool isHighOlder{low.empty() || (!high.empty() && high.front().sequence < low.front().sequence)};
        std::deque<Line>& queue{isHighOlder ? high : low};
        const Line& line{queue.front()};
        if (block.events > 0 && block.text.size() + line.text.size() > maxBytes)
            return;
        block.text += line.text;
        block.lastSequence = line.sequence;
        ++block.events;
        queue.pop_front();
    }
}

void LogWriter::closeFailedPart()
{
    // The block is written again to the next file, so none of it stays here.
    file.resize(fileSize);
    if (fileSize == headerSize)
    {
        file.remove();
        parts.removeLast();
    }
    file.close();
    setCurrentFile({});
}

void LogWriter::setCurrentFile(const QString& newPath)
{
    {
        const std::lock_guard guard{mutex};
        filePath = newPath;
    }
    progress.notify_all();
}

QString LogWriter::partPath(int part) const
{
    return path + QString{"-%1.jsonl"}.arg(part);
}
} // namespace smartflow::log
