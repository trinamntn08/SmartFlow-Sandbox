#pragma once
#include <QString>
#include <cstdlib>

namespace smartflow::log
{
/// @brief Where crash reports go and what is stored with them.
struct CrashOptions
{
    QString application;
    QString version;
    QString directory;   // receives attachments/<id>/ and reports/<id>.dmp, on Linux pending/<id>.dmp
    QString attachment;  // a file copied beside each dump, such as Session::tailFile(), or empty
    QString handler;     // empty selects crashpad_handler next to the running program
    int keptReports{10}; // 0 is no limit. The total size stays limited.
    int keptDays{30};    // 0 is no limit
};

/// @brief Lets a separate program write a dump when this process crashes. Only an application creates one.
///
/// Nothing is sent anywhere. When the handler cannot start, isActive() is false, a warning is logged and the
/// application runs on without crash reports.
class CrashCapture final
{
  public:
    explicit CrashCapture(const CrashOptions& options);
    ~CrashCapture();
    Q_DISABLE_COPY_MOVE(CrashCapture)

    bool isActive() const;

  private:
    bool active{false};
#ifdef Q_OS_WIN
    _invalid_parameter_handler previousHandler{nullptr};
#endif
};
} // namespace smartflow::log
