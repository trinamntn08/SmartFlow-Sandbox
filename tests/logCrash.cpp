// Crash reports: what is left in the report folder after this program, started as a child, crashes or ends.
#include <log/crash/crashCapture.h>
#include <log/logTail.h>
#include <log/session.h>
#include <QCoreApplication>
#include <QDirIterator>
#include <QJsonDocument>
#include <QProcess>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QTest>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <map>
#include <memory>
#include <stdexcept>
#include <thread>
#include <vector>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <crtdbg.h>
#include <dbgeng.h>
#include <wrl/client.h>
#endif

// The tests look for the names of these functions in the dumps. So the optimizer must leave their calls alone, and they
// are not in an unnamed namespace: a symbol file without compiler debug information names only external functions.
#ifdef Q_CC_MSVC
#pragma optimize("", off)
#endif
namespace crash_kinds
{
void accessViolation()
{
    int* volatile nowhere{nullptr};
    *nowhere = 1;
}

void stackOverflow()
{
    volatile char block[4096];
    block[0] = 1;
    if (block[0] == 1)
        stackOverflow();
    block[1] = 1;
}

void uncaughtException()
{
    throw std::runtime_error{"crash test"};
}

void throwInNoexcept() noexcept
{
    uncaughtException();
}

void callTerminate()
{
    std::terminate();
}

void callAbort()
{
    std::abort();
}

struct Base
{
    Base()
    {
        callUnfinishedObject();
    }

    virtual ~Base() = default;
    virtual void work() = 0;

    void callUnfinishedObject()
    {
        work();
    }
};

struct Derived final : Base
{
    void work() override {}
};

void callPureVirtual()
{
    const Derived object;
}

// Without a log session, Qt ends the process on Windows in a way that leaves no report.
void qtFatal()
{
    qFatal("last line of qtFatal");
}

#ifdef Q_OS_WIN
void corruptHeap()
{
    char* const block{static_cast<char*>(HeapAlloc(GetProcessHeap(), 0, 64))};
    memset(block - 16, 0x41, 96);
    HeapFree(GetProcessHeap(), 0, block);
    HeapValidate(GetProcessHeap(), 0, nullptr);
}

void passInvalidParameter()
{
    printf_s(nullptr);
}
#endif
} // namespace crash_kinds
#ifdef Q_CC_MSVC
#pragma optimize("", on)
#endif

namespace
{
struct CrashKind
{
    const char* name; // the name of the function
    void (*crash)();
};

constexpr CrashKind crashKinds[]{
    {"accessViolation", crash_kinds::accessViolation},
    {"stackOverflow", crash_kinds::stackOverflow},
    {"uncaughtException", crash_kinds::uncaughtException},
    {"throwInNoexcept", crash_kinds::throwInNoexcept},
    {"callTerminate", crash_kinds::callTerminate},
    {"callAbort", crash_kinds::callAbort},
    {"callPureVirtual", crash_kinds::callPureVirtual},
    {"qtFatal", crash_kinds::qtFatal},
#ifdef Q_OS_WIN
#ifndef _DEBUG
    // The debug C runtime has a lock of its own around the heap. A thread that crashes with the heap locked can wait
    // for it forever, while its owner waits for the heap.
    {"corruptHeap", crash_kinds::corruptHeap},
#endif
    {"passInvalidParameter", crash_kinds::passInvalidParameter},
#endif
};

// Without a console, Qt would send the messages of a child to the debugger.
void printMessage(QtMsgType type, const QMessageLogContext& context, const QString& message)
{
    std::puts(qFormatLogMessage(type, context, message).toUtf8().constData());
}

void crash(const QString& kind, bool onThread)
{
    for (const CrashKind& candidate : crashKinds)
    {
        if (kind != candidate.name)
            continue;
        if (onThread)
            std::thread{candidate.crash}.join();
        else
            candidate.crash();
    }
}

// Runs --crash <kind> <main|thread> <folder> [handler] [kept reports]. An unknown kind ends normally.
int runChild(const QStringList& arguments)
{
#ifdef Q_OS_WIN
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX); // no error dialog
    // A Debug build would open its own dialog before abort() ends the program.
    _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_DEBUG);
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_DEBUG);
    const _invalid_parameter_handler handlerBefore{_get_invalid_parameter_handler()};
#endif
    qSetMessagePattern("%{type} %{category}: %{message}");
    qInstallMessageHandler(printMessage);
    const QString kind{arguments.at(2)};

    smartflow::log::SessionOptions sessionOptions;
    sessionOptions.application = "log-crash-test";
    sessionOptions.directory = arguments.at(4) + " log";
    const smartflow::log::Session session{sessionOptions};

    smartflow::log::CrashOptions options;
    options.application = "log-crash-test";
    options.version = "1.0";
    options.directory = arguments.at(4);
    options.attachment = session.tailFile();
    options.handler = arguments.value(5);
    options.keptReports = arguments.value(6, "10").toInt();

    {
        const smartflow::log::CrashCapture capture{options};
        std::puts(capture.isActive() ? "active" : "inactive");
        std::fflush(stdout);
        std::getchar(); // returns when the test closes the input
        smartflow::log::write(smartflow::log::Level::Info, "test", "last line of " + kind);
        crash(kind, arguments.at(3) == "thread");
    }
#ifdef Q_OS_WIN
    if (_get_invalid_parameter_handler() != handlerBefore)
        return 2;
#endif
    return 0;
}

/// @brief This program running as a child. It waits after its start until finish() or closeWriteChannel().
class Child final : public QProcess
{
  public:
    Child(const QString& kind, const QString& where, const QString& folder, const QStringList& more = {})
    {
        start(QCoreApplication::applicationFilePath(), QStringList{"--crash", kind, where, folder} + more);
    }

    // Returns the lines that the child printed, or a note when it did not end. The handler prints to the error output.
    QStringList finish()
    {
        closeWriteChannel();
        if (state() != NotRunning && !waitForFinished())
            return {"the child did not end"};
        return QString::fromUtf8(readAll()).remove('\r').split('\n', Qt::SkipEmptyParts);
    }
};

QFileInfoList dumpsIn(const QString& folder)
{
    QFileInfoList dumps;
    QDirIterator files{folder, {"*.dmp"}, QDir::Files, QDirIterator::Subdirectories};
    while (files.hasNext())
        dumps.append(files.nextFileInfo());
    return dumps;
}

// Returns the files with this name pattern that are stored with the dumps.
QFileInfoList attachedFiles(const QString& folder, const QString& pattern)
{
    QFileInfoList files;
    for (const QFileInfo& dump : dumpsIn(folder))
        files += QDir{folder + "/attachments/" + dump.baseName()}.entryInfoList({pattern}, QDir::Files);
    return files;
}

// Returns the last message in each attached copy of a log tail, in alphabetical order. The tail was in use, as a
// memory-mapped file, when it was copied.
QStringList lastMessages(const QString& folder)
{
    QStringList messages;
    for (const QFileInfo& tail : attachedFiles(folder, "*.tail"))
    {
        const QList<QByteArray> lines{smartflow::log::readTail(tail.filePath())};
        messages << QJsonDocument::fromJson(lines.value(lines.size() - 1)).object()["message"].toString();
    }
    messages.sort();
    return messages;
}

#ifdef Q_OS_WIN
const wchar_t* wide(const QString& text)
{
    return reinterpret_cast<const wchar_t*>(text.utf16());
}

// Returns the function names on the crashing stack, or an empty list when the dump cannot be read. The debugger engine
// of Windows allows only one thread of a process to use it at a time.
QStringList crashingStack(const QString& dump)
{
    using Microsoft::WRL::ComPtr;
    ComPtr<IDebugClient5> client;
    ComPtr<IDebugControl4> control;
    ComPtr<IDebugSymbols3> symbols;
    if (FAILED(DebugCreate(IID_PPV_ARGS(&client))) || FAILED(client.As(&control)) || FAILED(client.As(&symbols)))
        return {};
    symbols->SetSymbolPathWide(wide(QDir::toNativeSeparators(QCoreApplication::applicationDirPath())));
    if (FAILED(client->OpenDumpFileWide(wide(QDir::toNativeSeparators(dump)), 0)) ||
        control->WaitForEvent(0, INFINITE) != S_OK)
        return {};

    ULONG type{0};
    ULONG process{0};
    ULONG thread{0};
    ULONG contextSize{0};
    alignas(CONTEXT) unsigned char context[4096]{};
    DEBUG_STACK_FRAME frames[64]{};
    ULONG frameCount{0};
    if (SUCCEEDED(control->GetStoredEventInformation(&type, &process, &thread, context, sizeof(context), &contextSize,
                                                     nullptr, 0, nullptr)))
        control->GetContextStackTrace(context, contextSize, frames, ULONG(std::size(frames)), nullptr, 0, 0,
                                      &frameCount);
    QStringList names;
    for (ULONG index{0}; index < frameCount; ++index)
    {
        char name[512]{};
        symbols->GetNameByOffset(frames[index].InstructionOffset, name, sizeof(name), nullptr, nullptr);
        names.append(QString::fromLatin1(name));
    }
    client->EndSession(DEBUG_END_PASSIVE);
    return names;
}
#endif
} // namespace

class LogCrashTests : public QObject
{
    Q_OBJECT
    // Every report folder has a space, an accent and a character outside the Windows code page in its path.
    QTemporaryDir root{QDir::tempPath() + QString::fromUtf8("/log crash \xC3\xA9\xE6\x97\xA5 XXXXXX")};
    std::map<QString, std::unique_ptr<Child>> crashes;

    QString path(const QString& name) const
    {
        return root.filePath(name);
    }

    // Windows cannot remove a running program. So a test that removes its own handler knows that the handler has ended.
    // QTRY_VERIFY repeats a check that succeeded, so a file that is gone counts as removed.
    static bool removeHandler(const QString& handler)
    {
        return QFile::remove(handler) || !QFile::exists(handler);
    }

    QString copyHandler(const QString& name) const
    {
        const QDir programs{QCoreApplication::applicationDirPath()};
        const QString copy{path(name)};
        QFile::copy(programs.filePath(programs.entryList({"crashpad_handler*"}, QDir::Files).value(0)), copy);
        return copy;
    }

#ifdef Q_OS_WIN
    // Creates a folder where Everyone (S-1-1-0) is denied new files and folders. Qt cannot set these rights.
    static bool makeReadOnly(const QString& folder)
    {
        if (!QDir{}.mkpath(folder))
            return false;
        QProcess icacls;
        icacls.start("icacls", {QDir::toNativeSeparators(folder), "/deny", "*S-1-1-0:(WD,AD)"});
        return icacls.waitForFinished() && icacls.exitCode() == 0;
    }
#endif

    static bool writeFile(const QString& name)
    {
        QFile file{name};
        return file.open(QIODevice::WriteOnly) && file.write("not a folder or program") > 0;
    }

  private slots:

    void initTestCase()
    {
        // All crashes run at the same time. Each has its own folder.
        QVERIFY(root.isValid());
        qputenv("SENTRY_DEBUG", "1"); // the library would print its steps
        for (const CrashKind& kind : crashKinds)
        {
            for (const char* where : {"main", "thread"})
            {
                const QString name{QString{kind.name} + ' ' + where};
                crashes[name] = std::make_unique<Child>(kind.name, where, path(name));
                crashes[name]->closeWriteChannel();
            }
        }
    }

    void crashLeavesOneReport_data()
    {
        QTest::addColumn<QString>("kind");
        for (const auto& [name, child] : crashes)
            QTest::newRow(qPrintable(name)) << name.section(' ', 0, 0);
    }

    void crashLeavesOneReport()
    {
        QFETCH(QString, kind);
        const QString name{QTest::currentDataTag()};
        const QStringList lines{crashes.at(name)->finish()};
        QCOMPARE(dumpsIn(path(name)).size(), 1);
        QCOMPARE(lastMessages(path(name)), QStringList{"last line of " + kind});
        QFile event{attachedFiles(path(name), "__sentry-event").value(0).filePath()};
        QVERIFY(event.open(QIODevice::ReadOnly) && event.readAll().contains("log-crash-test@1.0"));
#ifdef Q_OS_WIN
        const QStringList stack{crashingStack(dumpsIn(path(name)).first().filePath())};
        QVERIFY2(!stack.filter(kind).isEmpty(), qPrintable("the stack is " + stack.join(", ")));
        // A function in an unnamed namespace of the log module has a name only when the module has debug information.
        if (kind == "qtFatal")
            QVERIFY2(!stack.filter("handleMessage").isEmpty(), qPrintable("the stack is " + stack.join(", ")));
#endif
        QCOMPARE(lines, QStringList{"active"});
    }

    void normalExitLeavesNoReport()
    {
        const QString folder{path("normal exit")};
        const QString handler{copyHandler("normal exit handler.exe")};
        Child child{"none", "main", folder, {handler}};
        QCOMPARE(child.finish(), QStringList{"active"});
        QCOMPARE(child.exitCode(), 0);
        QCOMPARE(child.readAllStandardError(), QByteArray{});
        QTRY_VERIFY(removeHandler(handler));
        QVERIFY(dumpsIn(folder).isEmpty());
    }

    void failedStartIsLoggedOnce_data()
    {
        QTest::addColumn<QString>("folder");
        QTest::addColumn<QString>("handler");
        QTest::addColumn<QString>("reason");
        const QString file{path("file")};
        const QString brokenHandler{path("broken.exe")};
        QVERIFY(writeFile(file) && writeFile(brokenHandler));
        QTest::newRow("handler is missing") << path("no handler") << path("missing.exe") << "missing.exe";
        QTest::newRow("handler is not a program") << path("bad handler") << brokenHandler << "broken.exe";
        QTest::newRow("folder is a file") << file << QString{} << "file";
#ifdef Q_OS_WIN
        QVERIFY(makeReadOnly(path("read-only")));
        QTest::newRow("folder is read-only") << path("read-only") << QString{} << "read-only";
#endif
    }

    void failedStartIsLoggedOnce()
    {
        QFETCH(QString, folder);
        QFETCH(QString, handler);
        QFETCH(QString, reason);
        Child child{"none", "main", folder, {handler}};
        const QStringList lines{child.finish()};
        QCOMPARE(child.exitCode(), 0);
        QCOMPARE(lines.size(), 2);
        QVERIFY2(lines.first().startsWith("warning log.crash: "), qPrintable(lines.first()));
        QVERIFY2(lines.first().contains(QDir::toNativeSeparators(path(reason))), qPrintable(lines.first()));
        QCOMPARE(lines.last(), QString{"inactive"});
    }

    // Eight reports are more than 8 MB, the limit that the library uses when nobody sets one.
    void oldReportsAreRemoved()
    {
        const QString folder{path("kept")};
        const QStringList keepEight{QString{}, "8"};
        std::vector<std::unique_ptr<Child>> children;
        for (int index{0}; index < 9; ++index)
        {
            children.push_back(std::make_unique<Child>("accessViolation", "main", folder, keepEight));
            children.back()->closeWriteChannel();
        }
        for (const std::unique_ptr<Child>& child : children)
            child->finish();
        QCOMPARE(dumpsIn(folder).size(), 9);

        Child{"none", "main", folder, keepEight}.finish();
        QCOMPARE(dumpsIn(folder).size(), 8);
    }

    void previousCrashIsLoggedOnce()
    {
        const QString folder{path("previous")};
        Child{"accessViolation", "main", folder}.finish();
        QCOMPARE(dumpsIn(folder).size(), 1);
        const QStringList lines{Child{"none", "main", folder}.finish()};
        QCOMPARE(lines.size(), 2);
        QVERIFY2(lines.first().startsWith("warning log.crash: The previous run crashed"), qPrintable(lines.first()));
        QVERIFY2(lines.first().contains(QDir::toNativeSeparators(folder)), qPrintable(lines.first()));
        QCOMPARE((Child{"none", "main", folder}.finish()), QStringList{"active"});
    }

    void twoProcessesShareAFolder()
    {
        const QString folder{path("shared")};
        Child first{"accessViolation", "main", folder};
        QVERIFY(first.waitForReadyRead());
        Child{"callAbort", "main", folder}.finish();
        QCOMPARE(dumpsIn(folder).size(), 1);
        QCOMPARE(lastMessages(folder), QStringList{"last line of callAbort"});

        QCOMPARE(first.state(), QProcess::Running);
        first.finish();
        QCOMPARE(dumpsIn(folder).size(), 2);
        QCOMPARE(lastMessages(folder), (QStringList{"last line of accessViolation", "last line of callAbort"}));
    }

    // The library reads a server address from the environment.
    void nothingIsSent()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        const QString folder{path("not sent")};
        const QString handler{copyHandler("not sent handler.exe")};
        qputenv("SENTRY_DSN", "http://key@127.0.0.1:" + QByteArray::number(server.serverPort()) + "/1");
        Child child{"accessViolation", "main", folder, {handler}};
        qunsetenv("SENTRY_DSN");
        child.finish();
        QCOMPARE(dumpsIn(folder).size(), 1);
        QTRY_VERIFY(server.hasPendingConnections() || removeHandler(handler));
        QCoreApplication::processEvents();
        QVERIFY(!server.hasPendingConnections());
    }

    void cleanupTestCase()
    {
        if (!root.isValid()) // initTestCase already reported this. An empty QDir path means the working directory.
            return;
        QTRY_VERIFY(QDir{root.path()}.removeRecursively()); // a handler can still have a file open
    }
};

int main(int argc, char** argv)
{
    QCoreApplication application{argc, argv};
    const QStringList arguments{application.arguments()};
    if (arguments.value(1) == "--crash")
        return runChild(arguments);
    LogCrashTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "logCrash.moc"
