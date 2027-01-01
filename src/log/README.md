# Log module

Writes an application's log to a file, keeps the last lines through a crash, and can save a crash dump. Another Qt project can copy this folder. A program that also links the SmartFlow SDK needs the same version of both, because the SDK's workspace library contains the panel's classes.

| Part | CMake target | Needs |
| --- | --- | --- |
| [Session file](session.h) | `Log` | Qt Core |
| [Crash dumps](crash/crashCapture.h) | `LogCrash` | Qt Core and a download of sentry-native 0.17.8 during configuration |
| [Log panel](panel/logPanelWidget.h) | `LogPanel` | Qt Widgets |

## Use it in an application

```cmake
add_subdirectory(log)
target_link_libraries(my-app PRIVATE Log)
```

```cpp
#include <log/session.h>
#include <QCoreApplication>
#include <QDebug>
#include <QStandardPaths>

int main(int argc, char** argv)
{
    QCoreApplication app{argc, argv};
    smartflow::log::SessionOptions options;
    options.application = "my-app";
    options.version = "1.0.0";
    options.directory = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/logs";
    const smartflow::log::Session session{options};

    qInfo() << "Every Qt message is recorded from here on.";
    smartflow::log::write(smartflow::log::Level::Warning, "import", "Row skipped", "The date is missing.",
                          {{"row", 12}});
    return app.exec();
}
```

- Create one `Session`, in the application. A library logs through `qCWarning()` and a `QLoggingCategory`, and leaves the choice of destination to the application.
- Create the session before other threads start, and let it end after they have stopped.
- Use `smartflow::log::write()` when an event has values to search for. Use the Qt functions for the rest.
- Choose what is recorded with Qt's [category rules](https://doc.qt.io/qt-6/qloggingcategory.html#configuring-categories), for example `QT_LOGGING_RULES="my.category.debug=true"`.

## Add crash dumps

SmartFlow builds omit crash dumps by default. For local dumps, configure with `-DSMARTFLOW_CRASH_REPORTS=ON`. The following example is for another Qt project.

```cmake
add_subdirectory(log/crash)
target_link_libraries(my-app PRIVATE LogCrash)
log_deploy_crash_handler(my-app)
install(PROGRAMS $<TARGET_FILE:crashpad_handler> DESTINATION bin)
install(FILES "${log_crash_notices}" DESTINATION docs/notices)
```

```cpp
smartflow::log::CrashOptions crash;
crash.application = options.application;
crash.version = options.version;
crash.directory = options.directory + "/crashes";
crash.attachment = session.tailFile();
const smartflow::log::CrashCapture capture{crash};
```

`crashpad_handler` must stay next to the application. Without it the application still runs, `isActive()` is false and the log says why.

Keep the symbol file of every version you ship, which is the `.pdb` on Windows. A dump shows function names only together with the symbols of the same build.

## Add the Log panel

```cmake
add_subdirectory(log/panel)
target_link_libraries(my-app PRIVATE LogPanel)
```

```cpp
#include <log/panel/logModel.h>
#include <log/panel/logPanelWidget.h>

smartflow::log::LogModel log; // keeps the newest 2000 events
auto* const panel{new smartflow::log::LogPanelWidget{
    log, {smartflow::log::Level::Warning, smartflow::log::Level::Error}, {"import", "network"}}};
```

`append()` adds events and must run on the thread of the model. To show what the session records, pass the events on from `SessionOptions::observer`, which any thread can call. A subclass can add its own filters and wording, as [SmartFlow's Log](../workspace/ui/workspaceLogWidget.cpp) does.

## What is written

| File | Content |
| --- | --- |
| `<app>-<UTC time>-<process>-<part>.jsonl` | One JSON object per line. The first line describes the session, and a normal exit adds a last line |
| `<app>-<UTC time>-<process>.tail` | The newest lines, in shared memory backed by a file. A normal exit removes it, so one that stays behind usually belongs to a session that ended suddenly. It can also stay when another program had it open |
| `<app>-<UTC time>-<process>.lock` | Tells other copies of the application that the session is running |
| `crashes/reports/<id>.dmp` | The crash dump. On Linux the folder is `crashes/pending/` |
| `crashes/attachments/<id>/` | A copy of the tail from the moment of the crash |

[`LogLimits`](session.h) holds the size and age limits. Old sessions are removed when a new one starts.

## Privacy

The home folder, passwords, tokens and similar values are replaced before a line is written. The rules are in [redaction.cpp](redaction.cpp). They catch common forms, so avoid logging secrets in the first place. They need the name next to the value: log `password=...` in one message, and not a text that was cut in between.

A dump is never changed. It is a copy of parts of the program's memory and can contain user data. Nothing is sent anywhere.

## Limits

- The log survives a crash of the application. It is not made for power loss.
- When a program logs faster than the disk can follow, debug and info messages are dropped first. The log says how many.
- A disk that hangs, such as a lost network drive, does not stop the threads that log. It can delay the start of a session by up to 2 seconds, and the start of the crash capture and the end of the session until it answers. A fatal message also waits up to 2 seconds for the file.
- Keep the folder on a local disk. The tail is memory backed by a file, so a lost network drive or, on some Linux file systems, a full disk can end the program when it writes there.
- Windows ends a process at once for a fast-fail, such as a detected stack overrun. That leaves no dump. The tail still has the last lines.
- On Windows keep the path of the crash folder below 150 characters. With a longer path the copy of the tail is missing, but the tail itself stays in the log folder. From about 210 characters on there is no dump, and close to that limit no message about it either.
- Old files that were copied from another computer together with their `.lock` file are never removed, because nothing here can tell whether that session still runs.
- Do not delete the crash folder while the application runs. It is created at the start only.
- In a Debug build, the C runtime shows its own error box before the dump is written. A damaged heap can then block the program instead of ending it.
