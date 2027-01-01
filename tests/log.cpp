// The logging module: what an application, a second process and a killed process find in the log folder.
#include <log/logCleanup.h>
#include <log/logTail.h>
#include <log/redaction.h>
#include <log/session.h>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QLoggingCategory>
#include <QProcess>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSet>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QTimeZone>
#include <QVariant>
#include <algorithm>
#include <atomic>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <future>
#include <iostream>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <crtdbg.h>
#endif
using namespace std::chrono_literals;

namespace
{
Q_LOGGING_CATEGORY(runLog, "test.run")

constexpr qsizetype tailHeader{32};
constexpr int abortedCode{77}; // from the child process that ends with qFatal

QByteArray readFile(const QString& path)
{
    QFile file{path};
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}

bool writeFile(const QString& path, const QByteArray& content)
{
    QFile file{path};
    return file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
}

// A file of 100 bytes that was last changed some days ago.
bool writeOldFile(const QString& path, int days, const QByteArray& content = QByteArray(100, 'x'))
{
    QFile file{path};
    return writeFile(path, content) && file.open(QIODevice::ReadWrite) &&
           file.setFileTime(QDateTime::currentDateTimeUtc().addDays(-days), QFileDevice::FileModificationTime);
}

QStringList filesIn(const QTemporaryDir& folder)
{
    return QDir{folder.path()}.entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDir::Name);
}

smartflow::log::SessionOptions optionsFor(const QString& directory)
{
    smartflow::log::SessionOptions options;
    options.application = "app";
    options.version = "1.2.3";
    options.directory = directory;
    options.limits.retryInterval = 10ms;
    return options;
}

// Each line as an object. One that is not JSON becomes an empty object, which no test accepts.
QList<QJsonObject> parsed(const QList<QByteArray>& lines)
{
    QList<QJsonObject> objects;
    for (const QByteArray& line : lines)
        objects.append(QJsonDocument::fromJson(line).object());
    return objects;
}

// The lines of a session file. An unfinished last line is kept.
QList<QJsonObject> linesOf(const QString& path)
{
    QList<QByteArray> lines{readFile(path).split('\n')};
    if (lines.last().isEmpty())
        lines.removeLast();
    return parsed(lines);
}

// The lines between the first and the last one, which describe the session.
QList<QJsonObject> eventsOf(const QString& path)
{
    QList<QJsonObject> events;
    for (const QJsonObject& line : linesOf(path))
        if (!line.contains("session"))
            events.append(line);
    return events;
}

QStringList messagesOf(const QList<QJsonObject>& events)
{
    QStringList messages;
    for (const QJsonObject& event : events)
        messages.append(event["message"].toString());
    return messages;
}

/// @brief A message handler of the application, installed while it exists.
class HandlerSpy
{
  public:
    HandlerSpy() : before{qInstallMessageHandler(handle)}
    {
        const std::lock_guard lock{mutex};
        messages.clear();
    }

    ~HandlerSpy()
    {
        qInstallMessageHandler(before);
    }

    static QStringList seen()
    {
        const std::lock_guard lock{mutex};
        return messages;
    }

    static bool isInstalled()
    {
        return qInstallMessageHandler(handle) == handle;
    }

  private:
    static void handle(QtMsgType, const QMessageLogContext&, const QString& message)
    {
        const std::lock_guard lock{mutex};
        messages.append(message);
    }

    static inline std::mutex mutex;
    static inline QStringList messages;
    const QtMessageHandler before;
};

// What this program does when a test starts it as another process: argv is "child", a task and the log folder.
int runChild(const QString& task, const QString& directory)
{
    smartflow::log::SessionOptions options{optionsFor(directory)};
    if (task == "clean")
        options.limits.folderBytes = 0;
    if (task == "fatal")
    {
        std::signal(SIGABRT, [](int) { std::_Exit(abortedCode); });
        // The handler that the session replaces.
        qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString& message)
                               { std::cerr << message.toStdString() << std::endl; });
    }
    std::optional<smartflow::log::Session> session{std::in_place, options};
    const auto report{[&session]
                      {
                          std::cout << session->currentFile().toStdString() << '\n'
                                    << session->tailFile().toStdString() << std::endl;
                      }};
    if (task == "fatal")
    {
        qWarning("before the end");
        report();
        qFatal("the end");
    }
    if (task == "busy")
    {
        std::vector<std::thread> threads;
        for (int i{0}; i < 4; ++i)
            threads.emplace_back(
                []
                {
                    for (int n{0};; ++n)
                        smartflow::log::write(smartflow::log::Level::Info, "busy", QString{n % 200, 'x'});
                });
        report();
        threads[0].join(); // until the test stops this process
    }
    smartflow::log::write(smartflow::log::Level::Info, "child", "first line");
    smartflow::log::write(smartflow::log::Level::Info, "child", "last line");
    if (task == "retry") // until a later attempt to open the files works
        for (int i{0}; i < 500 && !session->flush(); ++i)
            std::this_thread::sleep_for(10ms);
    report();
    std::string line;
    std::getline(std::cin, line); // until the test closes the channel or stops this process
    session.reset();
    return 0;
}

/// @brief This program as another process that logs. Stopped at the end when it still runs.
class Child
{
  public:
    Child(const QString& task, const QString& directory)
    {
        process.start(QCoreApplication::applicationFilePath(), {"child", task, directory});
        while (process.waitForReadyRead(20'000))
        {
            output += process.readAllStandardOutput();
            if (output.count('\n') < 2)
                continue;
            const QStringList paths{QString::fromUtf8(output).split('\n')};
            file = paths[0].trimmed();
            tail = paths[1].trimmed();
            break;
        }
    }

    ~Child()
    {
        stop();
    }

    void stop()
    {
        process.kill();
        process.waitForFinished();
    }

    QProcess process;
    QByteArray output;
    QString file;
    QString tail;
};

#ifdef Q_OS_WIN
/// @brief Locks the content of the first file with a matching name, so that its creator cannot write to it.
class WriteBlocker
{
  public:
    explicit WriteBlocker(const QString& pathPattern)
        : pattern{QDir::toNativeSeparators(pathPattern).toStdWString()}, thread{[this] { blockFirstFile(); }}
    {
    }

    ~WriteBlocker()
    {
        stop();
    }

    // Ask after the file was created. False when it was not found in time, so that it has content.
    bool hasBlocked() const
    {
        LARGE_INTEGER size{};
        return isLocked && GetFileSizeEx(file, &size) && size.QuadPart == 0;
    }

    void stop()
    {
        isStopping = true;
        if (thread.joinable())
            thread.join();
        if (file != INVALID_HANDLE_VALUE)
            CloseHandle(std::exchange(file, INVALID_HANDLE_VALUE));
    }

  private:
    void blockFirstFile()
    {
        while (!isStopping && file == INVALID_HANDLE_VALUE)
        {
            WIN32_FIND_DATAW found;
            const HANDLE search{FindFirstFileW(pattern.c_str(), &found)};
            if (search == INVALID_HANDLE_VALUE)
                continue;
            FindClose(search);
            const std::wstring path{pattern.substr(0, pattern.rfind(L'\\') + 1) + found.cFileName};
            file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                               nullptr, OPEN_EXISTING, 0, nullptr);
        }
        isLocked = LockFile(file, 0, 0, 1000, 0);
    }

    const std::wstring pattern;
    HANDLE file{INVALID_HANDLE_VALUE};
    std::atomic<bool> isStopping{false};
    std::atomic<bool> isLocked{false};
    std::thread thread; // last, because it uses all of the above
};
#endif
} // namespace

class LogTests : public QObject
{
    Q_OBJECT

  private slots:

    void levelNames()
    {
        using smartflow::log::Level;
        QCOMPARE(smartflow::log::levelName(Level::Debug), QString{"debug"});
        QCOMPARE(smartflow::log::levelName(Level::Info), QString{"info"});
        QCOMPARE(smartflow::log::levelName(Level::Warning), QString{"warning"});
        QCOMPARE(smartflow::log::levelName(Level::Error), QString{"error"});
        QCOMPARE(smartflow::log::levelName(Level::Fatal), QString{"fatal"});
    }

    void eventBecomesOneJsonLine()
    {
        smartflow::log::Event event;
        event.sequence = 12;
        event.time = QDateTime{{2026, 12, 28}, {10, 20, 30, 456}, QTimeZone::UTC};
        event.level = smartflow::log::Level::Error;
        event.category = "run";
        event.message = QString::fromUtf8("first \"line\"\nsecond line, \xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80");
        event.details = "a\r\nb";
        event.fields = {{"run", 7}, {"nested", QJsonObject{{"on", true}}}};
        event.file = "main.cpp";
        event.line = 42;
        event.function = "int main()";
        event.thread = 99;

        const QByteArray line{smartflow::log::toJsonLine(event)};
        QCOMPARE(line.count('\n'), 1);
        QVERIFY(line.endsWith('\n'));
        QVERIFY(!line.contains('\r'));
        const QJsonObject expected{{"sequence", 12},
                                   {"time", "2026-12-28T10:20:30.456Z"},
                                   {"level", "error"},
                                   {"category", "run"},
                                   {"message", event.message},
                                   {"details", event.details},
                                   {"fields", event.fields},
                                   {"file", "main.cpp"},
                                   {"line", 42},
                                   {"function", "int main()"},
                                   {"thread", 99}};
        QCOMPARE(QJsonDocument::fromJson(line).object(), expected);
    }

    void eventLeavesOutEmptyValues()
    {
        smartflow::log::Event event;
        event.sequence = 1;
        event.time = QDateTime{{2026, 1, 2}, {3, 4, 5}, QTimeZone::UTC};
        event.message = "hello";
        const QJsonObject expected{
            {"sequence", 1}, {"time", "2026-01-02T03:04:05.000Z"}, {"level", "info"}, {"message", "hello"}};
        QCOMPARE(QJsonDocument::fromJson(smartflow::log::toJsonLine(event)).object(), expected);
    }

    void redactsText_data()
    {
        QTest::addColumn<QString>("original");
        QTest::addColumn<QString>("expected");
        const auto row{[](const char* name, const char* original, const char* expected)
                       { QTest::newRow(name) << QString{original} << QString{expected}; }};
        const auto unchanged{[&row](const char* text) { row(text, text, text); }};

        // The home folder is C:/Users/ann.
        row("home", "Open C:/Users/ann/a.txt", "Open ~/a.txt");
        row("home with backslashes", R"(Open C:\Users\ann\a.txt)", R"(Open ~\a.txt)");
        row("home with escaped backslashes", R"("C:\\Users\\ann\\a.txt")", R"("~\\a.txt")");
        row("only the home", "C:/Users/ann", "~");
        row("quoted home", R"('C:/Users/ann')", "'~'");
        row("home before a full stop", "Saved in C:/Users/ann.", "Saved in ~.");
        row("home before a space", "C:/Users/ann is full", "~ is full");
        row("home in a list", "C:/Users/ann/bin;C:/Users/ann", "~/bin;~");
        row("home in a file address", "file:///C:/Users/ann/a", "file:///~/a");
        unchanged("C:/Users/anna/a.txt");
        unchanged("C:/Users/ann-old/a.txt");
        unchanged("C:/Users/ann.old/a.txt");
        row("home after a compiler option", "-IC:/Users/ann/include", "-I~/include");
        row("home after a letter", "XC:/Users/ann/a.txt", "X~/a.txt");
        row("home after an escaped line break", R"(\nC:\\Users\\ann\\a.txt)", R"(\n~\\a.txt)");
        unchanged("C:/Users");
#ifdef Q_OS_WIN
        row("home in other case", R"(c:\USERS\Ann\a.txt)", R"(~\a.txt)");
#else
        unchanged("c:/USERS/Ann/a.txt");
#endif

        row("user and password", "GET https://user:pass@host/x", "GET https://***@host/x");
        row("only a user", "https://ghp_abc@host/x", "https://***@host/x");
        row("at sign in the password", "https://user:p@ss@host/x", "https://***@host/x");
        row("secret assignment inside the URL password", "https://user:abctoken=x@host", "https://***@host");
        row("semicolon and secret assignment inside the URL password", "https://user:abc;token=x@host",
            "https://***@host");
        row("URL password starting with a port-like number", "https://user:123;token=x@host", "https://***@host");
        row("ordinary assignment in a MySQL JDBC URL password", "jdbc:mysql://alice:123;mode=test@db/x",
            "jdbc:mysql://***@db/x");
        row("secret assignment in a MySQL JDBC URL password", "jdbc:mysql://alice:123;password=test@db/x",
            "jdbc:mysql://***@db/x");
        row("ordinary assignment in URL user info with a SQL Server scheme",
            "jdbc:sqlserver://alice:123;mode=test@db/x", "jdbc:sqlserver://***@db/x");
        row("SQL Server property that overlaps with URL user info and a path",
            "jdbc:sqlserver://alice:123;token=test@db/x;run=5", "jdbc:sqlserver://***;run=5");
        row("SQL Server secret before a later ordinary field overlapping URL user info and a path",
            "jdbc:sqlserver://alice:123;token=one;mode=private@db/x;run=5", "jdbc:sqlserver://***;run=5");
        row("SQL Server secret before a later ordinary field overlapping URL user info",
            "jdbc:sqlserver://alice:123;token=one;mode=private@db;run=5", "jdbc:sqlserver://***@db;run=5");
        row("SQL Server secret before a dotted ordinary field overlapping URL user info",
            "jdbc:sqlserver://alice:123;token=one;custom.name=private@db", "jdbc:sqlserver://***@db");
        row("SQL Server treats semicolons inside a braced ordinary property as value text",
            "jdbc:sqlserver://db:1433;mode={keep;at@host/path};token=value@private;run=5",
            "jdbc:sqlserver://db:1433;mode={keep;at@host/path};token=***;run=5");
        row("SQL Server treats semicolons inside a quoted ordinary property as value text",
            "jdbc:sqlserver://db:1433;mode=\"keep;at@host/path\";token=value@private;run=5",
            "jdbc:sqlserver://db:1433;mode=\"keep;at@host/path\";token=***;run=5");
        row("SQL Server secret containing an at sign before an ordinary field overlapping URL user info",
            "jdbc:sqlserver://alice:123;token=first@one;mode=private@db/x;run=5", "jdbc:sqlserver://***;run=5");
        row("SQL Server keeps ordinary fields when a later named secret contains an at sign",
            "jdbc:sqlserver://db:1433;token=one;mode=enabled;password=value@private;run=5",
            "jdbc:sqlserver://db:1433;token=***;mode=enabled;password=***;run=5");
        row("SQL Server user info before a later named property",
            "jdbc:sqlserver://alice:123;mode=test@db;password=xyz", "jdbc:sqlserver://***@db;password=***");
        row("SQL Server property with an at sign after a padded port", "jdbc:sqlserver://db:0001433;password=P@ss",
            "jdbc:sqlserver://db:0001433;password=***");
        row("# in the password", "https://user:pa#ss@host/x", "https://***@host/x");
        row("? in the password", "postgres://app:s3?cret@db/x", "postgres://***@db/x");
        row("? and # in the password", "https://user:a?b#c@host/x", "https://***@host/x");
        row("# at the start of the password", "https://user:#pass@host/x", "https://***@host/x");
        row("# in the password and a query", "https://user:pa#ss@host?token=abc@private-value",
            "https://***@host?token=***");
        row("? in the password after a user with an at sign", "https://me@corp.com:pa?ss@host/x", "https://***@host/x");
        row("# after a number that is not a port", "https://user:123456#ab@host/x", "https://***@host/x");
        row("password of a database", "jdbc:sqlserver://db:1433;user=sa;password=P#ss@word1",
            "jdbc:sqlserver://db:1433;user=sa;password=***");
        row("at sign in the password of a database", "jdbc:sqlserver://db:1433;user=sa;password=P@ssword1",
            "jdbc:sqlserver://db:1433;user=sa;password=***");
        row("at sign in the only connection property", "jdbc:sqlserver://db:1433;password=P@ss",
            "jdbc:sqlserver://db:1433;password=***");
        row("at sign in query after two hosts", "postgresql://h1:5432,h2:5433?password=abc@private-value",
            "postgresql://h1:5432,h2:5433?password=***");
        row("at sign in query after an empty port", "https://host:?token=abc@private-value", "https://host:?token=***");
        row("colon secret in query after an empty port", "https://host:?token:abc@private-value&run=5",
            "https://host:?token:***&run=5");
        row("equals secret after a query flag and an empty port", "https://host:?verbose&token=abc@private-value&run=5",
            "https://host:?verbose&token=***&run=5");
        row("colon secret after query flags and an empty port",
            "https://host:?verbose&dry%20run&token:abc@private-value&run=5",
            "https://host:?verbose&dry%20run&token:***&run=5");
        row("colon secret after a query flag and an empty port in a host list",
            "postgresql://h1:5432,h2:?verbose&token:abc@private-value", "postgresql://h1:5432,h2:?verbose&token:***");
        row("dotted secret name after a query flag", "https://host:?verbose&auth.token=abc@private-value&run=5",
            "https://host:?verbose&auth.token=***&run=5");
        row("punctuated short secret name after a query flag", "https://host:?verbose&filter[].sig:abc@private-value",
            "https://host:?verbose&filter[].sig:***");
        row("normalized secret name after a query flag", "https://host:?verbose&auth%2eT_O-K_E-N=abc@private-value",
            "https://host:?verbose&auth%2eT_O-K_E-N=***");
        row("at sign in a bare query flag", "https://host:?event@verbose&token=abc@private-value&run=5",
            "https://host:?event@verbose&token=***&run=5");
        row("dotted secret name after another query secret", "https://host:?verbose&token=abc@def&auth.token=x@y&run=5",
            "https://host:?verbose&token=***&run=5");
        row("password starting with a question mark before a separate query", "https://user:?abc@host?auth.token=x@y",
            "https://***@host?auth.token=***");
        row("URL password starting with a question mark and an ampersand", "https://user:?a&b@host",
            "https://***@host");
        row("colon secret in query after two hosts", "postgresql://h1:5432,h2:5433?password:abc@private-value",
            "postgresql://h1:5432,h2:5433?password:***");
        row("colon secret after a host list with user info", "postgresql://app:pw@h1:5432,h2:5433?password:abc@db",
            "postgresql://***@h1:5432,h2:5433?password:***");
        row("at sign in query after a user and a port", "https://user:pass@host:8080?x=a@b",
            "https://***@host:8080?x=a@b");
        row("at sign in query", "https://host?password=abc@private-value", "https://host?password=***");
        row("at sign in fragment", "https://user:pass@host#token=abc@private-value", "https://***@host#token=***");
        row("at sign in query after a port", "https://host:8080?password=abc@private-value",
            "https://host:8080?password=***");
        row("at sign in query after a zero-padded port", "https://host:000080?token=abc@private-value",
            "https://host:000080?token=***");
        row("at sign in fragment after a zero-padded port", "https://host:000443#auth.token:abc@private-value",
            "https://host:000443#auth.token:***");
        row("at sign in query after a port-like value with six significant digits",
            "https://host:123456?verbose&auth.token=abc@private-value", "https://***?verbose&auth.token=***");
        row("at sign in query after a nonnumeric port", "https://host:worker?token=abc@private-value",
            "https://***?token=***");
        row("at sign in query after an IPv6 host", "https://[::1]?password=abc@private-value",
            "https://[::1]?password=***");
        unchanged("https://host:8080/a@b?c=d");
        unchanged("https://host:?verbose&contact=a@b");
        unchanged("https://host:8080?x=a@b");
        unchanged("https://host:8080#a@b");
        unchanged("https://user:2024#abc@host"); // the same form as a host with a port
        unchanged("https://host:name?x=a/b@c");
        unchanged("https://host mail a@b");

        row("name=value", "login password=hunter2 done", "login password=*** done");
        row("spaces around =", "password = hunter2 done", "password = *** done");
        row("name: value", "Password: hunter2", "Password: ***");
        row("passwd", "passwd:hunter2", "passwd:***");
        row("secret", "client_secret=abc", "client_secret=***");
        row("camel case", "accessToken: abc", "accessToken: ***");
        row("api key", "api key: abc", "api key: ***");
        row("api_key", "MY_API_KEY=abc", "MY_API_KEY=***");
        row("x-api-key", "x-api-key: abc", "x-api-key: ***");
        row("address query", "https://h/?token=abc&user=bob", "https://h/?token=***&user=bob");
        row("list", "token=abc, run=5", "token=***, run=5");
        row("connection", "Server=x;Password=abc;Database=y", "Server=x;Password=***;Database=y");
        row("signs in the value", "password=ab,cd;ef&gh)", "password=***");
        row("quoted value", "password='a b' done", "password='***' done");
        row("unfinished quote", "password=\"a b", "password=\"***");
        row("arrow", "\"password\" => \"a b\"", "\"password\" => \"***\"");
        // moc does not understand raw strings with \" in them.
        row("JSON", "{\"password\": \"a\\\"b\", \"run\": 5}", "{\"password\": \"***\", \"run\": 5}");
        row("compact JSON", R"({"clientSecret":123,"run":5})", R"({"clientSecret":***,"run":5})");
        row("JSON list", R"({"secret": ["a", "b"]})", R"({"secret": ***})");
        row("JSON on several lines", "\"secret\": {\n\"a\": \"b\"\n},\n\"run\": 5", "\"secret\": ***,\n\"run\": 5");
        row("JSON in a string", "\"{\\\"token\\\":\\\"abc\\\",\\\"run\\\":5}\"",
            "\"{\\\"token\\\":\\\"***\\\",\\\"run\\\":5}\"");
        row("two secrets", "token=a password=b", "token=*** password=***");
        row("Authorization", "Authorization: Basic abc==\nHost: x", "Authorization: ***\nHost: x");
        row("Proxy-Authorization", "Proxy-Authorization: Digest a=\"b\", c=\"d\"", "Proxy-Authorization: ***");
        row("Bearer", "curl 'Bearer abc.def-1' done", "curl 'Bearer ***' done");
        row("lower case bearer", "with bearer abc", "with bearer ***");
        row("Bearer with spaces", "Bearer  private-token", "Bearer  ***");
        row("Bearer with tabs", "Bearer\t \tprivate-token done", "Bearer\t \t*** done");
        row("Bearer assignment", "Bearer  = private-token", "Bearer  = ***");
        row("Bearer colon", "Bearer  : private-token", "Bearer  : ***");
        row("Bearer mixed whitespace", "Bearer\t  :\tprivate-token done", "Bearer\t  :\t*** done");
        row("Bearer quoted assignment", "Bearer \t= 'private token' done", "Bearer \t= '***' done");
        row("Bearer quoted value", "Bearer  \"private token\" done", "Bearer  \"***\" done");
        row("quoted key with tabs", "\"Bearer\"\t:\t\"private token\"", "\"Bearer\"\t:\t\"***\"");
        unchanged("BearerCount: 2");
        unchanged("Bearer  \nNext line");

        // Commands, as a failed one is printed by Python.
        row("option", "Command 'tool --password hunter2' failed", "Command 'tool --password ***' failed");
        row("option in a list", "Command '['tool', '--password', 'hunter2']' failed",
            "Command '['tool', '--password', '***']' failed");
        row("option with a quoted value", "tool --api-key \"a b\" run", "tool --api-key \"***\" run");
        row("option with a short name", "tool --db-pass x -v", "tool --db-pass *** -v");
        row("option with a separator", "tool --token : x", "tool --token : ***");
        row("option with a tab", "tool --password\tprivate-token", "tool --password\t***");
        row("option with mixed whitespace", "tool --bearer  \t: private-token", "tool --bearer  \t: ***");
        row("option followed by a secret option", "tool --password \t--token\tvalue", "tool --password \t--token\t***");
        row("option in a sentence", "use --token to log in", "use --token *** log in");
        unchanged("tool --password --verbose");
        unchanged("tool --password -v");
        unchanged("tool --password \t--verbose");
        unchanged("tool --bearer\t -v");
        unchanged("tool --output file");
        unchanged("Wrong password -- try again");
        unchanged("Unexpected end--token missing");

        // What Qt prints for its containers.
        row("map of variants", R"(QMap(("password", QVariant(QString, "a b"))("run", QVariant(int, 5))))",
            R"(QMap(("password", ***)("run", QVariant(int, 5))))");
        row("map with a bracket in a text", "((\"token\", QVariant(QString, \"a ) b\"))(\"run\", 5))",
            "((\"token\", ***)(\"run\", 5))");
        row("map of numbers", R"(QMap(("password", 1234)("run", 5)))", R"(QMap(("password", ***)("run", 5)))");
        row("map of lists", R"(QMap(("secret", QVariant(QStringList, QList("a b", "c")))))",
            R"(QMap(("secret", ***)))");
        row("pair", R"(std::pair("Authorization","Basic abc"), std::pair("Host","x"))",
            R"(std::pair("Authorization","***"), std::pair("Host","x"))");
        row("escaped map", "\"QMap((\\\"token\\\", QVariant(QString, \\\"a b\\\")))\"",
            "\"QMap((\\\"token\\\", ***))\"");
        row("variant", R"(password: QVariant(QString, "a b") done)", "password: *** done");
        unchanged(R"({"field":"password","error":"empty"})");
        row("bracket in a password", "pwd=a(b),c run=5", "pwd=*** run=5");
        row("not a map", R"(Fields "password" and "user", 2 in all)", R"(Fields "password" and "user", 2 in all)");

        row("cookie", "Set-Cookie: a=b; c=d\nHost: x", "Set-Cookie: ***\nHost: x");
        row("credential", "credential: a", "credential: ***");
        row("credentials", "aws_credentials=a", "aws_credentials=***");
        row("signature", "Signature=a", "Signature=***");
        row("sig in an address", "https://h/c?sv=1&sig=a%2Fb%3D&se=2", "https://h/c?sv=1&sig=***&se=2");
        row("pass", "pass=x", "pass=***");
        row("pass after _", "DB_PASS=x", "DB_PASS=***");
        row("pass after a word", "user=bob pass=x", "user=bob pass=***");
        row("pass in a list", "user: bob, pass: x", "user: bob, pass: ***");
        row("pass on its own line", "db:\n  pass: x", "db:\n  pass: ***");
        row("pass in JSON", R"({"pass":"x"})", R"({"pass":"***"})");
        unchanged("Compass: north");
        unchanged("design=blue");
        unchanged("config=a");
        unchanged("bypass=on");
        unchanged("3 tests pass: ok");

        row("XML", "<user>ann</user><password>x y</password>", "<user>ann</user><password>***</password>");
        row("XML with an attribute", "<w:Password Type=\"t\">x</w:Password>",
            "<w:Password Type=\"t\">***</w:Password>");
        row("XML text section", "<token><![CDATA[a</b>]]></token>", "<token>***</token>");
        row("XML text section without an end", "<token><![CDATA[a b", "<token>***");
        unchanged("QList<Token> items; <b>5</b>");
        unchanged("<password></password><password/><run>5</run>");
        unchanged("<tokenCount>5</tokenCount>");
        unchanged("QList<Token>(5 items) a > b");

        unchanged("tokenizer: ready");
        unchanged("the token count is 5");
        unchanged("max_tokens=500");
        unchanged("tokenCount: 5");
        unchanged("Token::next failed");
        unchanged("Enter the password:");
        unchanged("Enter the password:\nName: ann");
        unchanged("secretary: Bob");
        unchanged("monkey: banana");
        unchanged("forbearer of news");
        unchanged("12:30:45 a=b c: d");
        unchanged("");
    }

    void redactsText()
    {
        QFETCH(QString, original);
        QFETCH(QString, expected);
        QCOMPARE(smartflow::log::Redactor{QStringList{"C:/Users/ann"}}.text(original, 1000), expected);
    }

    void redactsHomeOnlyWhenKnown()
    {
        QCOMPARE(smartflow::log::Redactor{QStringList{"/home/ann/"}}.text("/home/ann/a /mnt/home/ann/a", 100),
                 QString{"~/a /mnt/home/ann/a"});
        QCOMPARE(smartflow::log::Redactor{QStringList{"//server/users/ann"}}.text(R"(Open \\server\users\ann\a)", 100),
                 QString{R"(Open ~\a)"});
        QCOMPARE(smartflow::log::Redactor{QStringList{""}}.text("/a/b", 100), QString{"/a/b"});
        QCOMPARE(smartflow::log::Redactor{QStringList{"/"}}.text("/a/b", 100), QString{"/a/b"});
        QCOMPARE(smartflow::log::Redactor{QStringList{"C:/"}}.text("C:/a", 100), QString{"C:/a"});
    }

    void redactsEachFormOfHome_data()
    {
        QTest::addColumn<QString>("original");
        QTest::addColumn<QString>("expected");
        const auto row{[](const char* name, const char* original, const char* expected)
                       { QTest::newRow(name) << QString{original} << QString{expected}; }};
        const auto unchanged{[&row](const char* text) { row(text, text, text); }};

        // The home folder is C:/Users/ann.smith, and its short form is C:/Users/ANNSMI~1.SMI.
        row("long", "Open C:/Users/ann.smith/a.txt", "Open ~/a.txt");
        row("long with backslashes", R"(Open C:\Users\ann.smith\a.txt)", R"(Open ~\a.txt)");
        row("short", "Open C:/Users/ANNSMI~1.SMI/a.txt", "Open ~/a.txt");
        row("short with backslashes", R"(Open C:\Users\ANNSMI~1.SMI\a.txt)", R"(Open ~\a.txt)");
        row("short with escaped backslashes", R"("C:\\Users\\ANNSMI~1.SMI\\a.txt")", R"("~\\a.txt")");
        row("only the short form", "C:/Users/ANNSMI~1.SMI", "~");
        row("both", "C:/Users/ann.smith;C:/Users/ANNSMI~1.SMI/b", "~;~/b");
        row("a secret as well", "C:/Users/ANNSMI~1.SMI token=a", "~ token=***");
        unchanged("C:/Users/ANNSMI~1.SMITH/a.txt");
        unchanged("C:/Users/ANNSMI~10.SMI/a.txt");
        unchanged("C:/Users/ANNSMI~1/a.txt");
#ifdef Q_OS_WIN
        row("short in lower case", R"(c:\users\annsmi~1.smi\a.txt)", R"(~\a.txt)");
#endif
    }

    void redactsEachFormOfHome()
    {
        QFETCH(QString, original);
        QFETCH(QString, expected);
        const smartflow::log::Redactor redactor{QStringList{"C:/Users/ann.smith", "C:/Users/ANNSMI~1.SMI"}};
        QCOMPARE(redactor.text(original, 1000), expected);
    }

    void redactsNoOtherShortName()
    {
        // Without a dot in the short form, a longer number follows directly.
        const smartflow::log::Redactor withNumber{QStringList{"C:/Users/ann smith", "C:/Users/ANN~1"}};
        QCOMPARE(withNumber.text("C:/Users/ANN~1/a C:/Users/ANN~10/a", 100), QString{"~/a C:/Users/ANN~10/a"});
        // "ANN~1" is the short form of another name that starts with "ann".
        const smartflow::log::Redactor withoutNumber{QStringList{"C:/Users/ANN"}};
        QCOMPARE(withoutNumber.text("C:/Users/ANN/a C:/Users/ANN~1/a", 100), QString{"~/a C:/Users/ANN~1/a"});
    }

    void redactsQtContainers()
    {
        QString text;
        QDebug{&text} << QVariantMap{{"password", "hun\"ter2"}, {"run", 5}}
                      << QVariantHash{{"login", QVariantMap{{"api_key", QByteArray{"hun ter2"}}, {"run", 6}}}}
                      << QList<std::pair<QByteArray, QByteArray>>{{"Authorization", "Basic hun ter2"}, {"run", "7"}}
                      << QMap<QString, QString>{{"cookie", "hun ter2"}, {"run", "8"}};
        QCOMPARE(text.count("ter2"), 4);
        const QString cleaned{smartflow::log::Redactor{QStringList{}}.text(text, 10'000)};
        QVERIFY2(!cleaned.contains("ter2") && !cleaned.contains("hun"), qPrintable(cleaned));
        for (const char* value : {"5", "6", "7", "8"})
            QVERIFY2(cleaned.contains(value), qPrintable(cleaned));
    }

    void formsOfFolderHaveTheTarget()
    {
        // A home folder can be a link, as on systems where /home points to another disk.
        const QTemporaryDir folder;
        const QFileInfo parent{std::filesystem::canonical(QFileInfo{folder.path()}.filesystemFilePath())};
        const QString target{parent.filePath() + "/target"};
        const QString link{folder.filePath("link")};
        QVERIFY(QDir{}.mkdir(target));
#ifdef Q_OS_WIN
        // A junction needs no administrator rights.
        QProcess process;
        process.setNativeArguments(
            QString{R"(/c mklink /J "%1" "%2")"}.arg(QDir::toNativeSeparators(link), QDir::toNativeSeparators(target)));
        process.start("cmd.exe", QStringList{});
        QVERIFY(process.waitForFinished());
#else
        QVERIFY(QFile::link(target, link));
#endif
        const QStringList forms{smartflow::log::formsOfFolder(link)};
        QCOMPARE(forms.first(), link);
        QVERIFY2(forms.contains(target), qPrintable(forms.join(' ')));
        QCOMPARE(smartflow::log::formsOfFolder(target).count(target), 1);
        QCOMPARE(smartflow::log::formsOfFolder(folder.filePath("missing")), QStringList{folder.filePath("missing")});
#ifdef Q_OS_WIN
        QVERIFY(QDir{}.rmdir(link)); // only the link, before the folder is removed
#endif
    }

    void redactsFields()
    {
        const QJsonObject original{
            {"file", "C:/Users/ann/a"},
            {"C:/Users/ann/b", 1},
            {"password", 1234},
            {"tokenCount", 5},
            {"DB_PASS", "x"},
            {"compass", "north"},
            {"list", QJsonArray{"token=abc", 1, QJsonObject{{"api key", QJsonArray{"x"}}}}},
            {"nested", QJsonObject{{"note", QString{50, 'x'}}, {"none", QJsonValue::Null}}},
        };
        const QJsonObject cleaned{smartflow::log::Redactor{QStringList{"C:/Users/ann"}}.fields(original, 20)};
        QCOMPARE(cleaned["file"].toString(), QString{"~/a"});
        QCOMPARE(cleaned["~/b"].toInt(), 1);
        QCOMPARE(cleaned["password"].toString(), QString{"***"});
        QCOMPARE(cleaned["tokenCount"].toInt(), 5);
        QCOMPARE(cleaned["DB_PASS"].toString(), QString{"***"});
        QCOMPARE(cleaned["compass"].toString(), QString{"north"});
        QCOMPARE(cleaned["list"].toArray(), (QJsonArray{"token=***", 1, QJsonObject{{"api key", "***"}}}));
        QVERIFY(cleaned["nested"].toObject()["note"].toString().contains("30 characters left out"));
        QVERIFY(cleaned["nested"].toObject()["none"].isNull());
        QCOMPARE(cleaned.size(), original.size());
    }

    void longTextKeepsStartAndEnd()
    {
        const smartflow::log::Redactor redactor{QStringList{"C:/Users/ann"}};
        const QString exact{QString{10, 'a'}};
        QCOMPARE(redactor.text(exact, 10), exact);
        QCOMPARE(redactor.text("start" + QString{90, 'x'} + "finis", 10),
                 QString{"start [... 90 characters left out ...] finis"});

        // A cut never leaves half of a character that needs two UTF-16 units.
        const QString smile{QString::fromUtf8("\xF0\x9F\x98\x80")};
        const QString cut{redactor.text(smile.repeated(20), 10)};
        QCOMPARE(QString::fromUtf8(cut.toUtf8()), cut);
        QVERIFY(cut.startsWith(smile) && cut.endsWith(smile));

        // The secret is hidden before the text is cut, so its end is not left over.
        const QString secret{redactor.text("password=" + QString{100, 's'}, 20)};
        QCOMPARE(secret, QString{"password=***"});
    }

    void tailKeepsLinesInOrder()
    {
        const QTemporaryDir folder;
        const QString path{folder.filePath("a.tail")};
        {
            smartflow::log::LogTail tail{path, 1000};
            QVERIFY(tail.isOpen());
            QCOMPARE(QFileInfo{path}.size(), 1000);
            QCOMPARE(smartflow::log::readTail(path), QList<QByteArray>{});
            tail.append("one\n");
            tail.append("two\n");
            tail.append("three\n");
            QCOMPARE(smartflow::log::readTail(path), (QList<QByteArray>{"one", "two", "three"}));
            QCOMPARE(QFileInfo{path}.size(), 1000);
        }
        QVERIFY(!QFile::exists(path));
        QVERIFY(!smartflow::log::LogTail(folder.filePath("missing/a.tail"), 1000).isOpen());
        QVERIFY(!smartflow::log::LogTail(path, tailHeader).isOpen());
        QVERIFY(!QFile::exists(path));
    }

    void tailKeepsNewestLinesWhenFull()
    {
        const QTemporaryDir folder;
        const QString path{folder.filePath("a.tail")};
        constexpr int capacity{100};
        smartflow::log::LogTail tail{path, tailHeader + capacity};
        QList<QByteArray> written;
        for (int i{0}; i < 100; ++i)
        {
            written.append(QByteArray::number(i) + QByteArray(i % 23, 'x'));
            tail.append(written.last() + '\n');
            const QList<QByteArray> kept{smartflow::log::readTail(path)};
            QVERIFY(!kept.isEmpty());
            QCOMPARE(kept, written.last(kept.size()));
            qsizetype size{0};
            for (const QByteArray& line : kept)
                size += line.size() + 1;
            QVERIFY(size <= capacity);
            // Only one line can be missing: the one that was partly overwritten.
            if (kept.size() < written.size())
                QVERIFY(size + written[written.size() - kept.size() - 1].size() + 1 >= capacity);
        }

        // A line that does not fit changes nothing.
        const QList<QByteArray> before{smartflow::log::readTail(path)};
        tail.append(QByteArray(capacity, 'y') + '\n');
        QCOMPARE(smartflow::log::readTail(path), before);
    }

    void tailLeavesOutTornLine()
    {
        const QTemporaryDir folder;
        const QString path{folder.filePath("a.tail")};
        constexpr int capacity{100};
        for (const int lines : {3, 40})
        {
            smartflow::log::LogTail tail{path, tailHeader + capacity};
            for (int i{0}; i < lines; ++i)
                tail.append("line " + QByteArray::number(100 + i) + '\n');
            const QList<QByteArray> whole{smartflow::log::readTail(path)};
            QVERIFY(whole.size() >= 3);

            // Stop in the middle of a line of 30 bytes: it was announced, and 20 bytes were copied.
            QByteArray content{readFile(path)};
            quint64 finished{0};
            std::memcpy(&finished, content.constData() + 24, sizeof finished);
            const quint64 started{finished + 30};
            std::memcpy(content.data() + 16, &started, sizeof started);
            for (quint64 i{0}; i < 20; ++i)
                content[tailHeader + qsizetype((finished + i) % capacity)] = 'X';
            const QString torn{folder.filePath("torn.tail")};
            QVERIFY(writeFile(torn, content));

            const QList<QByteArray> kept{smartflow::log::readTail(torn)};
            QVERIFY(kept.size() >= 3);
            QCOMPARE(kept, whole.last(kept.size()));
        }
    }

    void tailRejectsOtherFiles()
    {
        const QTemporaryDir folder;
        const QString path{folder.filePath("a.tail")};
        smartflow::log::LogTail tail{path, 200};
        tail.append("line\n");
        const QByteArray content{readFile(path)};
        QCOMPARE(content.size(), 200);
        const QString copy{folder.filePath("copy.tail")};

        QCOMPARE(smartflow::log::readTail(copy), QList<QByteArray>{}); // missing
        for (const QByteArray& other : {QByteArray{}, QByteArray{"text"}, QByteArray(200, '\0'),
                                        QByteArray(200, '\xff'), content.first(100), 'x' + content.sliced(1)})
        {
            QVERIFY(writeFile(copy, other));
            QCOMPARE(smartflow::log::readTail(copy), QList<QByteArray>{});
        }
        QVERIFY(writeFile(copy, content));
        QCOMPARE(smartflow::log::readTail(copy), QList<QByteArray>{"line"});
    }

    void sessionNamesAreUnique()
    {
        const QRegularExpression pattern{QString{R"(^app-\d{8}T\d{9}Z-%1$)"}.arg(QCoreApplication::applicationPid())};
        QSet<QString> names;
        for (int i{0}; i < 50; ++i)
        {
            const QString name{smartflow::log::newSessionName("app")};
            QVERIFY2(pattern.match(name).hasMatch(), qPrintable(name));
            names.insert(name);
        }
        QCOMPARE(names.size(), 50);
    }

    void cleanupRemovesOldSessions()
    {
        const QTemporaryDir folder;
        const QStringList old{"app-20260101T000000000Z-1-1.jsonl", "app-20260101T000000000Z-1-2.jsonl",
                              "app-20260101T000000000Z-1.tail"};
        // The last change counts, so a session that ran for a long time is not old when it ends.
        const QStringList kept{"app-20260101T000000000Z-2-1.jsonl", "app-20260101T000000000Z-2-2.jsonl"};
        for (const QString& name : old)
            QVERIFY(writeOldFile(folder.filePath(name), 31));
        QVERIFY(writeOldFile(folder.filePath(kept[0]), 31));
        QVERIFY(writeOldFile(folder.filePath(kept[1]), 29));
        smartflow::log::cleanLogFolder(folder.path(), "app", {});
        QCOMPARE(filesIn(folder), kept);
    }

    void cleanupLimitsFolderSize()
    {
        const QTemporaryDir folder;
        for (int days{1}; days <= 6; ++days)
            QVERIFY(writeOldFile(folder.filePath(QString{"app-20260101T00000000%1Z-7-1.jsonl"}.arg(days)), days));
        QVERIFY(writeOldFile(folder.filePath("other.txt"), 1, QByteArray(5000, 'x'))); // does not count
        smartflow::log::LogLimits limits;
        limits.folderBytes = 350;
        smartflow::log::cleanLogFolder(folder.path(), "app", limits);
        QCOMPARE(filesIn(folder), (QStringList{"app-20260101T000000001Z-7-1.jsonl", "app-20260101T000000002Z-7-1.jsonl",
                                               "app-20260101T000000003Z-7-1.jsonl", "other.txt"}));
    }

    void cleanupKeepsOtherFiles()
    {
        const QTemporaryDir folder;
        const QStringList names{"app-20260101T000000000Z-1-1.jsonl.bak",
                                "app-20260101T000000000Z-1.jsonl",
                                "app-20260101T000000000Z-1.txt",
                                "app-20260101T0000Z-1-1.jsonl",
                                "app-notes.jsonl",
                                "app-other-20260101T000000000Z-1-1.jsonl",
                                "app2-20260101T000000000Z-1.tail",
                                "my-app-20260101T000000000Z-1-1.jsonl",
                                "notes.txt"};
        for (const QString& name : names)
            QVERIFY(writeOldFile(folder.filePath(name), 400));
        QVERIFY(QDir{folder.path()}.mkdir("app-20260101T000000000Z-1-2.jsonl"));
        const QStringList before{filesIn(folder)};
        const QString ours{folder.filePath("app-20260101T000000000Z-1-1.jsonl")};
        QVERIFY(writeOldFile(ours, 400));
        smartflow::log::LogLimits limits;
        limits.folderBytes = 0;
        smartflow::log::cleanLogFolder(folder.path(), "app", limits);
        QCOMPARE(filesIn(folder), before);

        // The dot in a name stands for itself.
        smartflow::log::cleanLogFolder(folder.path(), "ap.", limits);
        QCOMPARE(filesIn(folder), before);
        smartflow::log::cleanLogFolder(folder.filePath("missing"), "app", limits);
        QCOMPARE(filesIn(folder), before);
    }

    void cleanupKeepsRunningSessions()
    {
        const QTemporaryDir folder;
        const QString running{"app-20260101T000000000Z-1"};
        const QString killed{"app-20260101T000000000Z-2"};
        QLockFile lock{folder.filePath(running + ".lock")};
        QVERIFY(lock.tryLock(0));
        // The process that wrote this lock no longer exists.
        QVERIFY(writeOldFile(folder.filePath(killed + ".lock"), 31, "4999999\napp\n\n\n\n"));
        for (const QString& session : {running, killed})
        {
            QVERIFY(writeOldFile(folder.filePath(session + "-1.jsonl"), 31));
            QVERIFY(writeOldFile(folder.filePath(session + ".tail"), 31));
        }
        smartflow::log::LogLimits limits;
        limits.folderBytes = 0;
        smartflow::log::cleanLogFolder(folder.path(), "app", limits);
        QCOMPARE(filesIn(folder), (QStringList{running + "-1.jsonl", running + ".lock", running + ".tail"}));

        lock.unlock();
        smartflow::log::cleanLogFolder(folder.path(), "app", limits);
        QCOMPARE(filesIn(folder), QStringList{});
    }

    void cleanupRemovesLocksWithoutSession()
    {
        // What stays when a lock could be created but not written. It has no process number, so only its age tells.
        const QTemporaryDir folder;
        const QString empty{"app-20260101T000000000Z-1.lock"};
        const QString justCreated{"app-20260101T000000000Z-2.lock"};
        const QString stopped{"app-20260101T000000000Z-3.lock"};
        const QString running{"app-20260101T000000000Z-4.lock"};
        QVERIFY(writeOldFile(folder.filePath(empty), 1, ""));
        QVERIFY(writeFile(folder.filePath(justCreated), ""));
        QVERIFY(writeFile(folder.filePath(stopped), "4999999\napp\n\n\n\n"));
        QLockFile lock{folder.filePath(running)};
        QVERIFY(lock.tryLock(0));
        smartflow::log::cleanLogFolder(folder.path(), "app", {});
        QCOMPARE(filesIn(folder), (QStringList{justCreated, running}));
    }

#ifdef Q_OS_WIN
    void failedCleanupLockIsNotForever()
    {
        // The lock cannot be written, as on a full disk.
        for (int attempt{0}; attempt < 100; ++attempt)
        {
            const QTemporaryDir folder;
            const QString old{folder.filePath("app-20260101T000000000Z-1-1.jsonl")};
            bool hasFailed{false};
            {
                WriteBlocker blocker{folder.filePath("app-cleanup.lock")};
                smartflow::log::cleanLogFolder(folder.path(), "app", {});
                hasFailed = blocker.hasBlocked();
            }
            if (!hasFailed)
                continue;
            QVERIFY(writeOldFile(old, 31));
            smartflow::log::cleanLogFolder(folder.path(), "app", {});
            QCOMPARE(filesIn(folder), QStringList{});
            return;
        }
        QSKIP("The lock was always written before the test could prevent it.");
    }

    void sessionContinuesAfterFailedLock()
    {
        // The first lock cannot be written, as on a full disk. In another process, because Qt keeps that file open.
        for (int attempt{0}; attempt < 50; ++attempt)
        {
            const QTemporaryDir folder;
            WriteBlocker blocker{folder.filePath("app-2*.lock")};
            Child child{"retry", folder.path()};
            if (!blocker.hasBlocked())
                continue;
            QVERIFY(!child.file.isEmpty());
            child.process.closeWriteChannel();
            QVERIFY(child.process.waitForFinished());
            QCOMPARE(messagesOf(eventsOf(child.file)), (QStringList{"first line", "last line"}));
            QCOMPARE(linesOf(child.file).last()["session"].toString(), QString{"end"});

            // The empty lock stays until a cleanup finds that its process has ended.
            blocker.stop();
            const QStringList locks{filesIn(folder).filter(".lock")};
            QCOMPARE(locks.size(), 1);
            QVERIFY(writeOldFile(folder.filePath(locks[0]), 1, ""));
            smartflow::log::cleanLogFolder(folder.path(), "app", {});
            QCOMPARE(filesIn(folder), QStringList{QFileInfo{child.file}.fileName()});
            return;
        }
        QSKIP("The lock was always written before the test could prevent it.");
    }
#endif

    void cleanupWaitsForNobody()
    {
        const QTemporaryDir folder;
        const QString old{folder.filePath("app-20260101T000000000Z-1-1.jsonl")};
        QVERIFY(writeOldFile(old, 31));
        QLockFile lock{smartflow::log::cleanupLockFile(folder.path(), "app")};
        QVERIFY(lock.tryLock(0));
        smartflow::log::cleanLogFolder(folder.path(), "app", {});
        QVERIFY(QFile::exists(old));
        lock.unlock();

        // A process that was stopped while it cleaned, and one that was stopped before the clock was set back.
        for (const int days : {1, -1})
        {
            QVERIFY(writeOldFile(old, 31));
            QVERIFY(writeOldFile(smartflow::log::cleanupLockFile(folder.path(), "app"), days, ""));
            smartflow::log::cleanLogFolder(folder.path(), "app", {});
            QCOMPARE(filesIn(folder), QStringList{});
        }
    }

    void sessionRecordsQtMessages()
    {
        const QTemporaryDir folder;
        const HandlerSpy spy;
        QString path;
        int line{0};
        {
            smartflow::log::Session session{optionsFor(folder.path())};
            path = session.currentFile();
            qDebug("a debug message");
            qInfo("two\nlines");
            line = __LINE__ + 1;
            qWarning("a warning");
            qCCritical(runLog) << QString::fromUtf8("\xC3\xA9\xE2\x82\xAC");
            QVERIFY(session.flush());
            QCOMPARE(eventsOf(path).size(), 4);
        }
        const QList<QJsonObject> events{eventsOf(path)};
        QCOMPARE(messagesOf(events), (QStringList{"a debug message", "two\nlines", "a warning",
                                                  QString::fromUtf8("\"\xC3\xA9\xE2\x82\xAC\"")}));
        QCOMPARE(spy.seen(), messagesOf(events));
        const QStringList levels{"debug", "info", "warning", "error"};
        for (int i{0}; i < events.size(); ++i)
        {
            QCOMPARE(events[i]["level"].toString(), levels[i]);
            QCOMPARE(events[i]["sequence"].toInt(), i + 1);
            QCOMPARE(events[i]["category"].toString(), QString{i == 3 ? "test.run" : "default"});
            QCOMPARE(events[i]["file"].toString(), QString{"log.cpp"});
            QVERIFY(events[i]["function"].toString().contains("sessionRecordsQtMessages"));
            QCOMPARE(events[i]["thread"].toInteger(), qint64(quintptr(QThread::currentThreadId())));
        }
        QCOMPARE(events[2]["line"].toInt(), line);
    }

    void sessionRecordsStructuredEvents()
    {
        const QTemporaryDir folder;
        smartflow::log::write(smartflow::log::Level::Error, "run", "nobody listens"); // without a session
        QString path;
        {
            smartflow::log::Session session{optionsFor(folder.path())};
            path = session.currentFile();
            smartflow::log::write(smartflow::log::Level::Error, "run", "failed", "the details", {{"run", 7}});
            smartflow::log::write(smartflow::log::Level::Fatal, "run", "only a record");
        }
        smartflow::log::write(smartflow::log::Level::Error, "run", "nobody listens");
        const QList<QJsonObject> events{eventsOf(path)};
        QCOMPARE(messagesOf(events), (QStringList{"failed", "only a record"}));
        QCOMPARE(events[0]["details"].toString(), QString{"the details"});
        QCOMPARE(events[0]["fields"].toObject(), (QJsonObject{{"run", 7}}));
        QCOMPARE(events[1]["level"].toString(), QString{"fatal"});
    }

    void sessionDescribesItself()
    {
        const QTemporaryDir folder;
        const QString directory{folder.filePath("new/logs")};
        const QDateTime before{QDateTime::currentDateTimeUtc()};
        QString path;
        {
            const smartflow::log::Session session{optionsFor(directory)};
            path = session.currentFile();
            const QFileInfo file{path};
            const QRegularExpression pattern{
                QString{R"(^(app-\d{8}T\d{9}Z-%1)-1\.jsonl$)"}.arg(QCoreApplication::applicationPid())};
            const QString name{pattern.match(file.fileName()).captured(1)};
            QVERIFY2(!name.isEmpty(), qPrintable(path));
            QCOMPARE(session.tailFile(), file.dir().filePath(name + ".tail"));
            QVERIFY(QFile::exists(session.tailFile()));
            QVERIFY(QFile::exists(file.dir().filePath(name + ".lock")));
        }
        QCOMPARE(QDir{directory}.entryList(QDir::Files), QStringList{QFileInfo{path}.fileName()});

        const QList<QJsonObject> lines{linesOf(path)};
        QCOMPARE(lines.size(), 2);
        QCOMPARE(lines[0]["session"].toString(), QString{"start"});
        QCOMPARE(lines[0]["application"].toString(), QString{"app"});
        QCOMPARE(lines[0]["version"].toString(), QString{"1.2.3"});
        QCOMPARE(lines[0]["process"].toInteger(), QCoreApplication::applicationPid());
        QCOMPARE(lines[0]["part"].toInt(), 1);
        QCOMPARE(lines[0]["qt"].toString(), QString{qVersion()});
        QVERIFY(!lines[0]["system"].toString().isEmpty());
        QCOMPARE(lines[1]["session"].toString(), QString{"end"});
        QCOMPARE(lines[1]["dropped"].toInt(-1), 0);
        const QDateTime start{QDateTime::fromString(lines[0]["time"].toString(), Qt::ISODateWithMs)};
        const QDateTime end{QDateTime::fromString(lines[1]["time"].toString(), Qt::ISODateWithMs)};
        QVERIFY(before <= start && start <= end && end <= QDateTime::currentDateTimeUtc());
    }

    void sessionHidesSecretsEverywhere()
    {
        const QTemporaryDir folder;
        const HandlerSpy spy;
        smartflow::log::SessionOptions options{optionsFor(folder.path())};
        options.limits.messageLength = 100;
        options.limits.detailsLength = 200;
        QString observed;
        options.observer = [&observed](const smartflow::log::Event& event)
        { observed += smartflow::log::toJsonLine(event); };
        QString path;
        QByteArray tail;
        {
            smartflow::log::Session session{options};
            path = session.currentFile();
            qWarning("password=hunter2 in %s", qPrintable(QDir::homePath() + "/a.txt"));
            smartflow::log::write(smartflow::log::Level::Info, "run", QString{500, 'm'},
                                  "token: hunter2 " + QString{500, 'd'},
                                  {{"secret", "hunter2"}, {"folder", QDir::homePath()}});
            smartflow::log::write(smartflow::log::Level::Info, QDir::homePath() + " token=hunter2 " + QString{500, 'c'},
                                  "message");
            tail = smartflow::log::readTail(session.tailFile()).join('\n');
        }
        for (const QByteArray& text : {readFile(path), tail, observed.toUtf8()})
        {
            QCOMPARE(text.count("***"), 4);
            QCOMPARE(text.count('~'), 3);
            QVERIFY(!text.contains("hunter2"));
            QVERIFY(!text.contains(QDir::homePath().toUtf8()));
        }
        const QJsonObject event{eventsOf(path)[1]};
        QVERIFY(event["message"].toString().size() < 150);
        QVERIFY(event["details"].toString().size() > 200 && event["details"].toString().size() < 250);
        QVERIFY(eventsOf(path)[2]["category"].toString().size() < 150);
    }

#ifdef Q_OS_WIN
    void sessionHidesShortFormOfHome()
    {
        const QString home{QDir::toNativeSeparators(QDir::homePath())};
        wchar_t buffer[MAX_PATH]{};
        QVERIFY(GetShortPathNameW(reinterpret_cast<const wchar_t*>(home.utf16()), buffer, MAX_PATH) > 0);
        const QString shortHome{QString::fromWCharArray(buffer)}; // the same as home when the name is short enough
        const QTemporaryDir folder;
        smartflow::log::Session session{optionsFor(folder.path())};
        for (const QString& path : {home, shortHome, QDir::fromNativeSeparators(shortHome)})
            smartflow::log::write(smartflow::log::Level::Info, "run", path);
        QVERIFY(session.flush());
        QCOMPARE(messagesOf(eventsOf(session.currentFile())), (QStringList{"~", "~", "~"}));
    }
#endif

    void observerRunsWithoutLock()
    {
        const QTemporaryDir folder;
        smartflow::log::SessionOptions options{optionsFor(folder.path())};
        smartflow::log::Session* running{nullptr};
        QList<quint64> sequences;
        Qt::HANDLE thread{nullptr};
        bool finished{false};
        options.observer = [&](const smartflow::log::Event& event)
        {
            if (event.category == "other")
                return;
            sequences.append(event.sequence);
            thread = QThread::currentThreadId();
            // Both would wait forever for a lock that this call holds.
            const std::future<void> other{
                std::async(std::launch::async,
                           [] { smartflow::log::write(smartflow::log::Level::Info, "other", "from another thread"); })};
            finished = other.wait_for(20s) == std::future_status::ready && running->flush(20s);
        };
        smartflow::log::Session session{options};
        running = &session;
        smartflow::log::write(smartflow::log::Level::Info, "run", "one");
        QVERIFY(finished);
        QCOMPARE(thread, QThread::currentThreadId());
        smartflow::log::write(smartflow::log::Level::Info, "run", "two");
        QCOMPARE(sequences, (QList<quint64>{1, 3}));
    }

    void observerCanLogAndThrow()
    {
        const QTemporaryDir folder;
        const HandlerSpy spy;
        smartflow::log::SessionOptions options{optionsFor(folder.path())};
        int calls{0};
        options.observer = [&calls](const smartflow::log::Event&)
        {
            ++calls;
            qWarning("from the observer");
            smartflow::log::write(smartflow::log::Level::Error, "observer", "from the observer");
            throw std::runtime_error{"from the observer"};
        };
        QString path;
        {
            smartflow::log::Session session{options};
            path = session.currentFile();
            smartflow::log::write(smartflow::log::Level::Info, "run", "one");
            smartflow::log::write(smartflow::log::Level::Info, "run", "two");
        }
        QCOMPARE(calls, 2);
        QCOMPARE(messagesOf(eventsOf(path)), (QStringList{"one", "two"}));
        // Only the handler of the application gets what the observer logs.
        QCOMPARE(spy.seen(), (QStringList{"from the observer", "from the observer"}));
    }

    void sessionRestoresHandler()
    {
        const QTemporaryDir folder;
        const HandlerSpy spy;
        QStringList paths;
        for (const char* message : {"one", "two"})
        {
            smartflow::log::Session session{optionsFor(folder.path())};
            paths.append(session.currentFile());
            QVERIFY_THROWS_EXCEPTION(std::logic_error, smartflow::log::Session{optionsFor(folder.path())});
            qInfo("%s", message);
        }
        QVERIFY(spy.isInstalled());
        qInfo("three");
        QCOMPARE(spy.seen(), (QStringList{"one", "two", "three"}));
        QVERIFY(paths[0] != paths[1]);
        QCOMPARE(filesIn(folder).size(), 2); // the refused session left nothing
        QCOMPARE(messagesOf(eventsOf(paths[0])), QStringList{"one"});
        QCOMPARE(messagesOf(eventsOf(paths[1])), QStringList{"two"});
    }

    void laterHandlerSurvivesSession()
    {
        const QTemporaryDir folder;
        const HandlerSpy spy;
        static QtMessageHandler below;
        static QStringList later;
        later.clear();
        const auto forward{[](QtMsgType type, const QMessageLogContext& context, const QString& message)
                           {
                               later.append(message);
                               below(type, context, "later " + message);
                           }};
        std::optional<smartflow::log::Session> session{std::in_place, optionsFor(folder.path())};
        below = qInstallMessageHandler(forward);
        qInfo("one");
        session.reset();
        qInfo("two");
        QCOMPARE(later, (QStringList{"one", "two"}));
        QCOMPARE(spy.seen(), (QStringList{"later one", "later two"}));

        // The next session replaces that handler, which still forwards to the handler of a session.
        session.emplace(optionsFor(folder.path()));
        const QString path{session->currentFile()};
        qInfo("three");
        session.reset();
        QCOMPARE(messagesOf(eventsOf(path)), QStringList{"three"});
        qInfo("four");
        QCOMPARE(later, (QStringList{"one", "two", "three", "four"}));
        QCOMPARE(spy.seen(), (QStringList{"later one", "later two", "later three", "later four"}));

        // Its owner removes it by putting back what it found: the handler of a session that has ended.
        qInstallMessageHandler(below);
        qInfo("five");
        session.emplace(optionsFor(folder.path()));
        qInfo("six");
        session.reset();
        QVERIFY(spy.isInstalled());
        QCOMPARE(later.size(), 4);
        QCOMPARE(spy.seen().sliced(4), (QStringList{"five", "six"}));
    }

    void laterHandlerFollowsNewBaseHandler()
    {
        const QTemporaryDir folder;
        const HandlerSpy oldBase;
        static QtMessageHandler below;
        static QStringList newBase;
        newBase.clear();
        const auto later{[](QtMsgType type, const QMessageLogContext& context, const QString& message)
                         { below(type, context, "later " + message); }};
        std::optional<smartflow::log::Session> session{std::in_place, optionsFor(folder.path())};
        below = qInstallMessageHandler(later);
        session.reset();
        qInstallMessageHandler(below); // the later handler outlived the session, and is removed now

        qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString& message)
                               { newBase.append(message); });
        session.emplace(optionsFor(folder.path()));
        below = qInstallMessageHandler(later);
        qInfo("one");
        session.reset();
        qInfo("two");
        session.emplace(optionsFor(folder.path()));
        qInfo("three");
        session.reset();
        qInfo("four");
        QCOMPARE(newBase, (QStringList{"later one", "later two", "later three", "later four"}));
        QCOMPARE(oldBase.seen(), QStringList{});
    }

    void severalLaterHandlersGetEachMessageOnce()
    {
        const QTemporaryDir folder;
        const HandlerSpy base;
        static QtMessageHandler belowFirst;
        static QtMessageHandler belowSecond;
        std::optional<smartflow::log::Session> session{std::in_place, optionsFor(folder.path())};
        belowFirst =
            qInstallMessageHandler([](QtMsgType type, const QMessageLogContext& context, const QString& message)
                                   { belowFirst(type, context, "first " + message); });
        session.reset();
        session.emplace(optionsFor(folder.path()));
        belowSecond =
            qInstallMessageHandler([](QtMsgType type, const QMessageLogContext& context, const QString& message)
                                   { belowSecond(type, context, "second " + message); });
        qInfo("one");
        session.reset();
        qInfo("two");
        session.emplace(optionsFor(folder.path()));
        const QString path{session->currentFile()};
        qInfo("three");
        session.reset();
        QCOMPARE(messagesOf(eventsOf(path)), QStringList{"three"});
        qInfo("four");
        QCOMPARE(base.seen().size(), 4);
        for (const QString& message : base.seen())
            QCOMPARE(message.count("first") + message.count("second"), 2);
    }

    void threadsKeepOrder()
    {
        const QTemporaryDir folder;
        smartflow::log::SessionOptions options{optionsFor(folder.path())};
        constexpr int threadCount{8};
        constexpr int perThread{1000};
        QString path;
        QList<QByteArray> tail;
        {
            smartflow::log::Session session{options};
            path = session.currentFile();
            std::vector<std::thread> threads;
            for (int thread{0}; thread < threadCount; ++thread)
                threads.emplace_back(
                    [thread]
                    {
                        for (int n{0}; n < perThread; ++n)
                            smartflow::log::write(smartflow::log::Level::Info, QString::number(thread),
                                                  QString::number(n));
                    });
            for (std::thread& thread : threads)
                thread.join();
            tail = smartflow::log::readTail(session.tailFile());
        }
        const QList<QJsonObject> events{eventsOf(path)};
        QCOMPARE(events.size(), threadCount * perThread);
        QList<int> next(threadCount, 0);
        for (int i{0}; i < events.size(); ++i)
        {
            QCOMPARE(events[i]["sequence"].toInt(), i + 1);
            const int thread{events[i]["category"].toString().toInt()};
            QCOMPARE(events[i]["message"].toString(), QString::number(next[thread]++));
        }
        QVERIFY(tail.size() > 100);
        QCOMPARE(parsed(tail), events.last(tail.size()));
    }

    void fullQueueDropsDebugFirst()
    {
        const QTemporaryDir folder;
        const QString directory{folder.filePath("logs")};
        QVERIFY(writeFile(directory, "a file in the place of the folder"));
        smartflow::log::SessionOptions options{optionsFor(directory)};
        options.limits.queuedEvents = 10;
        options.limits.reservedForWarnings = 5;
        QString path;
        {
            smartflow::log::Session session{options};
            for (int i{0}; i < 20; ++i)
                smartflow::log::write(smartflow::log::Level(i % 2), "low", QString::number(i));
            for (int i{0}; i < 8; ++i)
                smartflow::log::write(smartflow::log::Level(2 + i % 2), "high", QString::number(i));
            QVERIFY(QFile::remove(directory));
            QTRY_VERIFY(session.flush());
            QTRY_COMPARE(eventsOf(session.currentFile()).size(), 16);
            smartflow::log::write(smartflow::log::Level::Info, "low", "after");
            path = session.currentFile();
        }
        QList<QJsonObject> events{eventsOf(path)};
        QCOMPARE(messagesOf(events.first(15)),
                 (QStringList{"3", "4", "5", "6", "7", "8", "9", "0", "1", "2", "3", "4", "5", "6", "7"}));
        QCOMPARE(events[6]["category"].toString(), QString{"low"});
        QCOMPARE(events[7]["category"].toString(), QString{"high"});
        // 10 did not fit, and 3 made place for warnings.
        QCOMPARE(events[15]["level"].toString(), QString{"warning"});
        QCOMPARE(events[15]["category"].toString(), QString{"log"});
        QVERIFY(events[15]["message"].toString().contains("13"));
        QCOMPARE(events[15]["fields"].toObject()["dropped"].toInt(), 13);
        QCOMPARE(events[16]["message"].toString(), QString{"after"});
        QCOMPARE(events.size(), 17);
        QCOMPARE(linesOf(path).last()["dropped"].toInt(), 13);
    }

    void fullQueueCountsBytes()
    {
        const QTemporaryDir folder;
        const QString directory{folder.filePath("logs")};
        QVERIFY(writeFile(directory, "a file in the place of the folder"));
        smartflow::log::SessionOptions options{optionsFor(directory)};
        options.limits.queuedBytes = 3000;
        QString path;
        {
            smartflow::log::Session session{options};
            const QString kilobyte{1000, 'x'};
            for (int i{0}; i < 5; ++i)
                smartflow::log::write(smartflow::log::Level::Info, "low", kilobyte);
            for (int i{0}; i < 3; ++i)
                smartflow::log::write(smartflow::log::Level::Error, "high", kilobyte);
            smartflow::log::write(smartflow::log::Level::Info, "low", "small enough");
            QVERIFY(QFile::remove(directory));
            QTRY_VERIFY(session.flush());
            path = session.currentFile();
        }
        QStringList categories;
        for (const QJsonObject& event : eventsOf(path))
            categories.append(event["category"].toString());
        QCOMPARE(categories, (QStringList{"high", "high", "low", "log"}));
        QCOMPARE(linesOf(path).last()["dropped"].toInt(), 6);
    }

    void tooLargeWarningPushesNothingOut()
    {
        const QTemporaryDir folder;
        const QString directory{folder.filePath("logs")};
        QVERIFY(writeFile(directory, "a file in the place of the folder"));
        smartflow::log::SessionOptions options{optionsFor(directory)};
        options.limits.queuedBytes = 3000;
        smartflow::log::Session session{options};
        smartflow::log::write(smartflow::log::Level::Info, "low", "one");
        smartflow::log::write(smartflow::log::Level::Error, "high", "too large", QString{5000, 'x'});
        smartflow::log::write(smartflow::log::Level::Info, "low", "two");
        QVERIFY(QFile::remove(directory));
        QTRY_VERIFY(session.flush());
        QTRY_COMPARE(eventsOf(session.currentFile()).size(), 3);
        const QList<QJsonObject> events{eventsOf(session.currentFile())};
        QCOMPARE(messagesOf(events.first(2)), (QStringList{"one", "two"}));
        QCOMPARE(events[2]["fields"].toObject()["dropped"].toInt(), 1);
    }

    void sessionStaysInItsFolder()
    {
        const QTemporaryDir folder;
        QVERIFY(QDir{folder.path()}.mkdir("other"));
        const auto goBack{qScopeGuard([before{QDir::currentPath()}] { QDir::setCurrent(before); })};
        QVERIFY(QDir::setCurrent(folder.path()));
        smartflow::log::SessionOptions options{optionsFor("logs")};
        options.limits.partBytes = 1000;
        {
            smartflow::log::Session session{options};
            QVERIFY(QDir::isAbsolutePath(session.currentFile()) && QDir::isAbsolutePath(session.tailFile()));
            QVERIFY(QDir::setCurrent(folder.filePath("other")));
            for (int i{0}; i < 20; ++i)
                smartflow::log::write(smartflow::log::Level::Info, "run", QString::number(i));
            QVERIFY(session.flush());
            QVERIFY(!session.currentFile().endsWith("-1.jsonl"));
        }
        QCOMPARE(filesIn(folder), (QStringList{"logs", "other"}));
        QVERIFY(QDir{folder.filePath("logs")}.entryList(QDir::Files).size() > 1);
        QVERIFY(QDir{folder.filePath("other")}.isEmpty());
    }

    void sessionWithoutDirectoryChangesNothing()
    {
        const QTemporaryDir folder;
        const HandlerSpy spy;
        const auto goBack{qScopeGuard([before{QDir::currentPath()}] { QDir::setCurrent(before); })};
        QVERIFY(QDir::setCurrent(folder.path()));
        const QString old{"app-20260101T000000000Z-1-1.jsonl"};
        QVERIFY(writeOldFile(old, 31));
        {
            const smartflow::log::Session session{optionsFor("")};
            QCOMPARE(session.currentFile(), QString{});
        }
        QCOMPARE(filesIn(folder), QStringList{old});
    }

    void sessionWaitsForFolder()
    {
        const QTemporaryDir folder;
        const QString directory{folder.filePath("logs")};
        const HandlerSpy spy;
        QVERIFY(writeFile(directory, "a file in the place of the folder"));
        smartflow::log::Session session{optionsFor(directory)};
        qInfo("before");
        QCOMPARE(session.currentFile(), QString{});
        QCOMPARE(session.tailFile(), QString{});
        QElapsedTimer timer;
        timer.start();
        QVERIFY(!session.flush(100ms));
        QVERIFY(timer.elapsed() < 5000);
        QVERIFY(QFile::remove(directory));
        QTRY_VERIFY(session.flush());
        qInfo("after");
        QVERIFY(session.flush());
        QCOMPARE(messagesOf(eventsOf(session.currentFile())), (QStringList{"before", "after"}));
        QCOMPARE(messagesOf(parsed(smartflow::log::readTail(session.tailFile()))), QStringList{"after"});
    }

    void sessionEndsWithoutFolder()
    {
        const QTemporaryDir folder;
        const HandlerSpy spy;
        QVERIFY(writeFile(folder.filePath("logs"), "a file in the place of the folder"));
        smartflow::log::SessionOptions options{optionsFor(folder.filePath("logs"))};
        options.limits.retryInterval = 1h;
        {
            const smartflow::log::Session session{options};
            qInfo("nowhere");
        }
        QCOMPARE(filesIn(folder), QStringList{"logs"});
    }

    void partsRotate()
    {
        const QTemporaryDir folder;
        smartflow::log::SessionOptions options{optionsFor(folder.path())};
        options.limits.partBytes = 2000;
        options.limits.partsPerSession = 3;
        QString first;
        {
            smartflow::log::Session session{options};
            first = session.currentFile();
            for (int i{0}; i < 100; ++i)
                smartflow::log::write(smartflow::log::Level::Info, "run", QString::number(i));
            QVERIFY(session.flush());
            QVERIFY(session.currentFile() != first);
        }
        QList<QJsonObject> events;
        QList<int> parts;
        for (const QFileInfo& file : QDir{folder.path()}.entryInfoList(QDir::Files, QDir::Time | QDir::Reversed))
        {
            QVERIFY(file.size() <= 2000);
            const QList<QJsonObject> lines{linesOf(file.filePath())};
            QCOMPARE(lines[0]["session"].toString(), QString{"start"});
            parts.append(lines[0]["part"].toInt());
            QVERIFY(file.fileName().endsWith(QString{"-%1.jsonl"}.arg(parts.last())));
            events.append(eventsOf(file.filePath()));
        }
        std::sort(parts.begin(), parts.end());
        QCOMPARE(parts.size(), 3);
        QCOMPARE(parts[0], 1);
        QVERIFY(parts[2] > 5);
        QCOMPARE(parts[1], parts[2] - 1);

        // Part 1 keeps the first events, and the other two the last ones without a gap.
        QSet<int> found;
        for (const QJsonObject& event : events)
            found.insert(event["message"].toString().toInt());
        QCOMPARE(found.size(), events.size());
        QVERIFY(found.contains(0) && found.contains(1) && found.contains(99) && !found.contains(50));
        for (int i{100 - int(eventsOf(first).size())}; i < 100; ++i)
            QVERIFY(found.contains(i));
    }

    void partOpenInAnotherProgramIsRemovedLater()
    {
        const QTemporaryDir folder;
        smartflow::log::SessionOptions options{optionsFor(folder.path())};
        options.limits.partBytes = 1000;
        options.limits.partsPerSession = 5;
        smartflow::log::Session session{options};
        const QString start{session.currentFile().chopped(QString{"1.jsonl"}.size())};
        const auto writeUntilPart{[&](int part)
                                  {
                                      const QString path{start + QString{"%1.jsonl"}.arg(part)};
                                      for (int i{0}; i < 1000 && session.currentFile() != path; ++i)
                                      {
                                          smartflow::log::write(smartflow::log::Level::Info, "run", QString::number(i));
                                          session.flush();
                                      }
                                      return session.currentFile() == path;
                                  }};
        const auto parts{[&]
                         {
                             QList<int> numbers;
                             for (int part{1}; part < 20; ++part)
                                 if (QFile::exists(start + QString{"%1.jsonl"}.arg(part)))
                                     numbers.append(part);
                             return numbers;
                         }};

        QVERIFY(writeUntilPart(2));
        QFile reader{session.currentFile()};
        QVERIFY(reader.open(QIODevice::ReadOnly));
        QVERIFY(writeUntilPart(8));
#ifdef Q_OS_WIN
        QCOMPARE(parts(), (QList<int>{1, 2, 6, 7, 8}));
#else
        QCOMPARE(parts(), (QList<int>{1, 5, 6, 7, 8})); // an open file can be removed here
#endif
        reader.close();
        QVERIFY(writeUntilPart(9));
        QCOMPARE(parts(), (QList<int>{1, 6, 7, 8, 9}));
    }

    void longLineGetsItsOwnPart()
    {
        const QTemporaryDir folder;
        smartflow::log::SessionOptions options{optionsFor(folder.path())};
        options.limits.partBytes = 1000;
        smartflow::log::Session session{options};
        for (const QString& message : {QString{"small"}, QString{2000, 'x'}, QString{"last"}})
            smartflow::log::write(smartflow::log::Level::Info, "run", message);
        QVERIFY(session.flush());
        QVERIFY(session.currentFile().endsWith("-3.jsonl"));
        QCOMPARE(messagesOf(eventsOf(session.currentFile())), QStringList{"last"});
    }

    void sessionContinuesAfterFailedPart()
    {
        const QTemporaryDir folder;
        smartflow::log::SessionOptions options{optionsFor(folder.path())};
        options.limits.partBytes = 1500; // for the header and two of the lines below
        smartflow::log::Session session{options};
        const QString first{session.currentFile()};
        // A folder in the place of the second part.
        const QString second{QString{first}.replace("-1.jsonl", "-2.jsonl")};
        QVERIFY(QDir{}.mkdir(second));
        for (const char* category : {"one", "two", "three"})
            smartflow::log::write(smartflow::log::Level::Info, category, QString{500, 'x'});
        QTRY_VERIFY(session.currentFile().isEmpty());
        QVERIFY(!session.flush(20ms));
        QVERIFY(QDir{}.rmdir(second));
        QTRY_VERIFY(session.flush());
        QCOMPARE(session.currentFile(), second);
        QCOMPARE(eventsOf(first).size(), 2);
        QCOMPARE(eventsOf(second).size(), 1);
        QCOMPARE(eventsOf(second)[0]["category"].toString(), QString{"three"});
    }

#ifdef Q_OS_WIN
    void sessionContinuesAfterFailedWrite()
    {
        const QTemporaryDir folder;
        const HandlerSpy spy;
        smartflow::log::Session session{optionsFor(folder.path())};
        const QString first{session.currentFile()};
        qInfo("one");
        QVERIFY(session.flush());

        // Writing behind the current end fails while another handle locks that range.
        const HANDLE other{CreateFileW(reinterpret_cast<const wchar_t*>(first.utf16()), GENERIC_READ,
                                       FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr)};
        QVERIFY(other != INVALID_HANDLE_VALUE);
        const DWORD size{DWORD(QFileInfo{first}.size())};
        QVERIFY(LockFile(other, size, 0, 1000, 0));
        qInfo("two");
        QTRY_VERIFY(session.currentFile() != first);
        CloseHandle(other);
        QTRY_VERIFY(session.flush());
        QCOMPARE(messagesOf(eventsOf(first)), QStringList{"one"});
        QCOMPARE(messagesOf(eventsOf(session.currentFile())), QStringList{"two"});
    }
#endif

    void warningOnWriterThreadIsNotRecorded()
    {
        const QTemporaryDir folder;
        // Qt reports the time of these locks while the writer thread removes the sessions they belong to. There are
        // enough of them to be still at work when the session has started.
        constexpr int lockCount{5};
        for (int i{0}; i < lockCount; ++i)
            QVERIFY(writeOldFile(folder.filePath(QString{"app-20260101T000000000Z-%1.lock"}.arg(i)), -400,
                                 "4999999\napp\n\n\n\n"));
        const HandlerSpy spy;
        smartflow::log::SessionOptions options{optionsFor(folder.path())};
        options.limits.folderBytes = 0;
        QString path;
        {
            const smartflow::log::Session session{options};
            path = session.currentFile();
            QTRY_COMPARE(spy.seen().filter("future").size(), lockCount);
        }
        QCOMPARE(filesIn(folder), QStringList{QFileInfo{path}.fileName()});
        QCOMPARE(eventsOf(path).size(), 0);
    }

    void killedProcessLeavesLastLine()
    {
        const QTemporaryDir folder;
        Child child{"wait", folder.path()};
        QVERIFY(!child.tail.isEmpty());
        child.stop();
        QCOMPARE(messagesOf(parsed(smartflow::log::readTail(child.tail))), (QStringList{"first line", "last line"}));

        // The next session keeps the files, because they are neither old nor too large.
        const smartflow::log::Session session{optionsFor(folder.path())};
        QVERIFY(QFile::exists(child.tail));
        QVERIFY(QFile::exists(child.file));
    }

    void processKilledWhileLoggingLeavesWholeLines()
    {
        const QTemporaryDir folder;
        for (int round{0}; round < 3; ++round)
        {
            Child child{"busy", folder.path()};
            QVERIFY(!child.tail.isEmpty());
            QTRY_VERIFY(QFileInfo{child.file}.size() > (1 + round) * 300'000);
            child.stop();

            const QList<QJsonObject> tail{parsed(smartflow::log::readTail(child.tail))};
            QVERIFY(tail.size() > 100);
            for (qsizetype i{1}; i < tail.size(); ++i)
                QCOMPARE(tail[i]["sequence"].toInteger(), tail[i - 1]["sequence"].toInteger() + 1);
            // The file can end in the middle of a line, and the tail is never behind it.
            const QList<QJsonObject> events{linesOf(child.file)};
            QVERIFY(tail.last()["sequence"].toInteger() >= events[events.size() - 2]["sequence"].toInteger());
        }
    }

    void fatalMessageReachesFile()
    {
        const QTemporaryDir folder;
        Child child{"fatal", folder.path()};
        // The error reporting of the system can take some seconds.
        QVERIFY(child.process.state() == QProcess::NotRunning || child.process.waitForFinished(60'000));
        // Through std::abort(), because only that lets a crash handler save a dump on Windows.
        QCOMPARE(child.process.exitCode(), abortedCode);
        const QList<QJsonObject> events{eventsOf(child.file)};
        QCOMPARE(messagesOf(events), (QStringList{"before the end", "the end"}));
        QCOMPARE(events[1]["level"].toString(), QString{"fatal"});
        QCOMPARE(messagesOf(parsed(smartflow::log::readTail(child.tail))), messagesOf(events));
        // Qt can print a locale diagnostic before the replaced handler's messages.
        const QList<QByteArray> stderrLines{child.process.readAllStandardError().replace('\r', "").split('\n')};
        const qsizetype warning{stderrLines.indexOf("before the end")};
        QVERIFY(warning >= 0);
        QCOMPARE(stderrLines.value(warning + 1), QByteArray{"the end"});
    }

    void processesShareFolder()
    {
        const QTemporaryDir folder;
        Child child{"wait", folder.path()};
        QVERIFY(!child.file.isEmpty());

        // A session that wants to empty the folder cannot touch the files of a running one, in both directions.
        smartflow::log::SessionOptions options{optionsFor(folder.path())};
        options.limits.folderBytes = 0;
        std::optional<smartflow::log::Session> session{std::in_place, options};
        const QString ours{session->currentFile()};
        QVERIFY(ours != child.file);
        Child cleaner{"clean", folder.path()};
        QVERIFY(!cleaner.file.isEmpty());
        for (Child* process : {&cleaner, &child})
        {
            process->process.closeWriteChannel();
            QVERIFY(process->process.waitForFinished());
            QCOMPARE(process->process.exitCode(), 0);
            QCOMPARE(messagesOf(eventsOf(process->file)), (QStringList{"first line", "last line"}));
            QCOMPARE(linesOf(process->file).last()["session"].toString(), QString{"end"});
        }
        QVERIFY(QFile::exists(ours));
        session.reset();

        // Now all of them have ended.
        session.emplace(options);
        QTRY_VERIFY(!QFile::exists(child.file) && !QFile::exists(cleaner.file) && !QFile::exists(ours));
    }

    void threadsLogWhileSessionEnds()
    {
        const QTemporaryDir folder;
        const HandlerSpy spy;
        std::atomic<bool> stop{false};
        std::atomic<bool> running{false};
        std::atomic<int> late{0};
        std::atomic<int> observed{0};
        std::vector<std::thread> threads;
        for (int i{0}; i < 4; ++i)
            threads.emplace_back(
                [&stop]
                {
                    while (!stop)
                    {
                        qInfo("from Qt");
                        smartflow::log::write(smartflow::log::Level::Info, "run", "structured");
                    }
                });
        const auto stopThreads{qScopeGuard(
            [&]
            {
                stop = true;
                for (std::thread& thread : threads)
                    thread.join();
            })};
        QStringList paths;
        for (int round{0}; round < 10; ++round)
        {
            smartflow::log::SessionOptions options{optionsFor(folder.path())};
            options.observer = [&](const smartflow::log::Event&)
            {
                ++observed;
                std::this_thread::sleep_for(20ms); // longer than the session needs to end
                if (!running)
                    ++late;
            };
            const int before{observed};
            running = true;
            {
                smartflow::log::Session session{options};
                paths.append(session.currentFile());
                QTRY_VERIFY(observed > before + 8);
            }
            running = false;
        }
        QCOMPARE(late, 0);
        for (const QString& path : paths)
        {
            const QList<QJsonObject> lines{linesOf(path)};
            QVERIFY(lines.size() > 8);
            QCOMPARE(lines.first()["session"].toString(), QString{"start"});
            QCOMPARE(lines.last()["session"].toString(), QString{"end"});
            QVERIFY(!lines.contains(QJsonObject{}));
        }
        QCOMPARE(filesIn(folder).size(), paths.size());
    }
};

int main(int argc, char** argv)
{
    const QCoreApplication app{argc, argv};
    const QStringList arguments{QCoreApplication::arguments()};
    if (arguments.size() == 4 && arguments[1] == "child")
    {
#ifdef Q_OS_WIN
        _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE); // no message box for qFatal in Debug
        _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
#endif
        return runChild(arguments[2], arguments[3]);
    }
    LogTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "log.moc"
