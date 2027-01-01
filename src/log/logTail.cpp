#include "logTail.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <new>

namespace smartflow::log
{
namespace
{
constexpr char tailMark[8]{"applog1"};
} // namespace

struct LogTail::Header
{
    char mark[8]{};
    quint64 capacity{0};
    std::atomic<quint64> started{0};
    std::atomic<quint64> finished{0};
};

LogTail::LogTail(const QString& path, qint64 fileSize) : file{path}
{
    static_assert(sizeof(Header) == 32 && std::atomic<quint64>::is_always_lock_free);
    if (fileSize <= qint64(sizeof(Header)) || !file.open(QIODevice::ReadWrite | QIODevice::Truncate))
        return;
    // Most file systems take the disk space for the zeros now. One that writes each change to a new place, such as
    // btrfs, still needs space later. When the system cannot write a page of the mapping, the process can stop, as also
    // happens when a network drive is lost.
    uchar* memory{nullptr};
    if (file.write(QByteArray(fileSize, '\0')) == fileSize && file.flush())
        memory = file.map(0, fileSize);
    if (!memory)
    {
        file.remove();
        return;
    }
    header = new (memory) Header;
    header->capacity = quint64(fileSize) - sizeof(Header);
    std::memcpy(header->mark, tailMark, sizeof tailMark);
}

LogTail::~LogTail()
{
    if (!header)
        return;
    file.unmap(reinterpret_cast<uchar*>(header));
    file.remove();
}

bool LogTail::isOpen() const
{
    return header;
}

void LogTail::append(const QByteArray& line)
{
    const auto size{quint64(line.size())};
    if (!header || size > header->capacity)
        return;
    const quint64 begin{header->finished.load(std::memory_order_relaxed)};
    // The process can stop between any two of these steps, so the fence and the release keep them in this order.
    header->started.store(begin + size, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    char* const ring{reinterpret_cast<char*>(header + 1)};
    const quint64 position{begin % header->capacity};
    const quint64 beforeWrap{std::min(size, header->capacity - position)};
    std::memcpy(ring + position, line.constData(), beforeWrap);
    std::memcpy(ring, line.constData() + beforeWrap, size - beforeWrap);
    header->finished.store(begin + size, std::memory_order_release);
}

QList<QByteArray> readTail(const QString& path)
{
    QFile file{path};
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QByteArray content{file.readAll()};

    struct
    {
        char mark[8];
        quint64 capacity;
        quint64 started;
        quint64 finished;
    } header;

    if (content.size() <= qsizetype(sizeof header))
        return {};
    std::memcpy(&header, content.constData(), sizeof header);
    const QByteArray ring{content.sliced(sizeof header)};
    if (std::memcmp(header.mark, tailMark, sizeof tailMark) != 0 || header.capacity != quint64(ring.size()) ||
        header.finished > header.started || header.started - header.finished > header.capacity)
        return {};

    // The line that was being copied can have overwritten the oldest bytes.
    const quint64 oldest{header.started > header.capacity ? header.started - header.capacity : 0};
    const quint64 position{oldest % header.capacity};
    const QByteArray text{(ring.sliced(position) + ring.first(position)).first(header.finished - oldest)};
    QList<QByteArray> lines{text.split('\n')};
    lines.removeLast(); // what follows the last line break
    if (oldest > 0 && !lines.isEmpty())
        lines.removeFirst(); // the start of this line can be missing
    return lines;
}
} // namespace smartflow::log
