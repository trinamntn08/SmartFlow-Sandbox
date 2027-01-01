#pragma once
#include <QByteArray>
#include <QFile>
#include <QList>
#include <QString>

namespace smartflow::log
{
/// @brief The last lines of the session in a memory-mapped file, which also exists while the tail does.
///
/// The system keeps what was copied to the mapping when the process is stopped, so the file is complete at any moment.
/// It starts with a header of 32 bytes in the byte order of the machine. The rest is a ring of text, in which byte
/// number n is at position n % capacity. The original signature keeps existing tail files readable.
///
///   0  char[8]  "applog1" and a zero
///   8  quint64  capacity of the ring
///  16  quint64  started: number of bytes, including a line that is being copied
///  24  quint64  finished: number of bytes without that line
class LogTail final
{
  public:
    // Replaces the file. Its size never changes.
    LogTail(const QString& path, qint64 fileSize);
    ~LogTail(); // removes the file
    Q_DISABLE_COPY_MOVE(LogTail)

    bool isOpen() const;
    // The line ends with a line break. One that is longer than the ring is left out. The caller lets only one thread
    // in.
    void append(const QByteArray& line);

  private:
    struct Header;
    QFile file;
    Header* header{nullptr}; // in the mapping, with the ring right after it
};

// The whole lines of a tail file or of a copy of it, oldest first and without line breaks. A line that was being copied
// or overwritten is left out. Empty when the file is not a tail.
QList<QByteArray> readTail(const QString& path);
} // namespace smartflow::log
