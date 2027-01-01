#pragma once
#include "logTail.h"
#include "session.h"
#include <QFile>
#include <QList>
#include <QLockFile>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>

namespace smartflow::log
{
// True while this thread works for the log. What Qt reports then goes to the previous handler only, so it cannot loop.
extern thread_local bool insideLog;

/// @brief Numbers the events and copies them to the tail and a queue. Its own thread writes the queue to the files.
class LogWriter final
{
  public:
    // Waits until the files are open, but not for long when the disk does not answer.
    explicit LogWriter(const SessionOptions& options);
    ~LogWriter(); // writes what is queued, then removes the tail and the lock
    Q_DISABLE_COPY_MOVE(LogWriter)

    // Gives the event its number and time. Never waits for the disk.
    void add(Event& event);
    bool flush(std::chrono::milliseconds timeout);
    QString currentFile() const;
    QString tailFile() const;

  private:
    struct Line
    {
        quint64 sequence;
        QByteArray text;
    };

    /// @brief Lines that left the queue together. They wait here for the next attempt when they cannot be written.
    struct Block
    {
        QByteArray text;
        qsizetype events{0};
        quint64 lastSequence{0};
    };

    // The caller holds the mutex.
    void enqueue(Event& event);
    bool makeRoom(qsizetype bytes, bool isImportant);
    void reportDropped();

    // Only on the writer thread.
    void run();
    bool openFiles();
    bool openPart();
    bool writeQueue();
    void takeBlock(qint64 maxBytes);
    void closeFailedPart();
    void setCurrentFile(const QString& path);
    QString partPath(int part) const;

    const SessionOptions options;

    mutable std::mutex mutex; // for everything up to the next comment
    std::condition_variable wake;
    std::condition_variable progress;
    std::deque<Line> low;       // debug and info
    std::deque<Line> high;      // warnings and errors
    qsizetype waitingEvents{0}; // in both queues and in the block
    qsizetype waitingBytes{0};
    quint64 lastSequence{0};
    quint64 writtenSequence{0};
    qint64 dropped{0};
    qint64 droppedReported{0};
    QString path;          // of the session files, without their endings
    QString filePath;      // of the part that is open
    bool isStarted{false}; // the first attempt to open the files is over
    bool isStopping{false};
    std::unique_ptr<QLockFile> lock;
    std::unique_ptr<LogTail> tail; // removed before the lock is released

    // Only for the writer thread.
    QFile file;
    qint64 fileSize{0};
    qint64 headerSize{0};
    QList<int> parts; // the numbers of the files that exist
    Block block;

    std::thread thread; // last, because it uses all of the above
};
} // namespace smartflow::log
