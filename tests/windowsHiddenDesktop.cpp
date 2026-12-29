#include <windows.h>

#include <array>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace
{
struct CloseKernelHandle
{
    void operator()(HANDLE handle) const
    {
        CloseHandle(handle);
    }
};

using Handle = std::unique_ptr<void, CloseKernelHandle>;

int fail(const char* operation)
{
    const DWORD error = GetLastError();
    std::fprintf(stderr, "windows-hidden-desktop: %s failed (Windows error %lu).\n", operation, error);
    return 1;
}

// Forward the original command line after the launcher name, preserving the child's quoting.
std::wstring childCommandLine(std::wstring_view commandLine)
{
    bool quoted = false;
    for (std::size_t index = 0; index < commandLine.size(); ++index)
    {
        const wchar_t character = commandLine[index];
        if (character == L'"')
        {
            quoted = !quoted;
        }
        else if (!quoted && (character == L' ' || character == L'\t'))
        {
            const std::size_t start = commandLine.find_first_not_of(L" \t", index);
            return std::wstring(commandLine.substr(start));
        }
    }
    return {};
}
} // namespace

int wmain(int argc, wchar_t**)
{
    if (argc < 2)
    {
        std::fputs("Usage: windows-hidden-desktop executable [arguments...]\n", stderr);
        return 2;
    }

    std::wstring name =
        L"SmartFlowTests-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64());
    const HDESK callerDesktop = GetThreadDesktop(GetCurrentThreadId());
    const auto desktop = std::unique_ptr<std::remove_pointer_t<HDESK>, decltype(&CloseDesktop)>{
        CreateDesktopW(name.c_str(), nullptr, nullptr, 0, DESKTOP_CREATEWINDOW, nullptr), CloseDesktop};
    if (!desktop)
    {
        return fail("CreateDesktopW");
    }
    if (callerDesktop && !SetThreadDesktop(callerDesktop))
    {
        return fail("SetThreadDesktop");
    }

    // Bind the child to a job at creation so killing the wrapper also ends its test process tree.
    const Handle job{CreateJobObjectW(nullptr, nullptr)};
    if (!job)
    {
        return fail("CreateJobObjectW");
    }
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
    {
        return fail("SetInformationJobObject");
    }

    constexpr std::array standardIds{STD_INPUT_HANDLE, STD_OUTPUT_HANDLE, STD_ERROR_HANDLE};
    std::array<Handle, standardIds.size()> standardHandles{};
    std::vector<HANDLE> inheritedHandles;
    for (std::size_t index = 0; index < standardIds.size(); ++index)
    {
        const HANDLE original = GetStdHandle(standardIds[index]);
        if (!original || original == INVALID_HANDLE_VALUE)
        {
            continue;
        }
        const HANDLE self = GetCurrentProcess();
        HANDLE copy{};
        if (!DuplicateHandle(self, original, self, &copy, 0, TRUE, DUPLICATE_SAME_ACCESS))
        {
            return fail("DuplicateHandle");
        }
        standardHandles[index].reset(copy);
        inheritedHandles.push_back(copy);
    }

    const DWORD attributeCount = inheritedHandles.empty() ? 1 : 2;
    SIZE_T size{};
    InitializeProcThreadAttributeList(nullptr, attributeCount, 0, &size);
    std::vector<unsigned char> storage(size);
    const auto list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    if (!InitializeProcThreadAttributeList(list, attributeCount, 0, &size))
    {
        return fail("InitializeProcThreadAttributeList");
    }
    const auto attributes =
        std::unique_ptr<std::remove_pointer_t<LPPROC_THREAD_ATTRIBUTE_LIST>, decltype(&DeleteProcThreadAttributeList)>{
            list, DeleteProcThreadAttributeList};
    HANDLE childJob = job.get();
    if (!UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_JOB_LIST, &childJob, sizeof(childJob), nullptr,
                                   nullptr))
    {
        return fail("UpdateProcThreadAttribute(job list)");
    }
    if (!inheritedHandles.empty() &&
        !UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inheritedHandles.data(),
                                   inheritedHandles.size() * sizeof(HANDLE), nullptr, nullptr))
    {
        return fail("UpdateProcThreadAttribute(standard handles)");
    }

    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    startup.StartupInfo.lpDesktop = name.data();
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = standardHandles[0].get();
    startup.StartupInfo.hStdOutput = standardHandles[1].get();
    startup.StartupInfo.hStdError = standardHandles[2].get();
    startup.lpAttributeList = list;

    PROCESS_INFORMATION processInfo{};
    std::wstring command = childCommandLine(GetCommandLineW());
    DWORD creationFlags = EXTENDED_STARTUPINFO_PRESENT;
    if (!GetConsoleWindow())
    {
        creationFlags |= CREATE_NO_WINDOW;
    }
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, !inheritedHandles.empty(), creationFlags, nullptr,
                        nullptr, &startup.StartupInfo, &processInfo))
    {
        return fail("CreateProcessW");
    }
    const Handle process{processInfo.hProcess};
    CloseHandle(processInfo.hThread);

    if (WaitForSingleObject(process.get(), INFINITE) != WAIT_OBJECT_0)
    {
        return fail("WaitForSingleObject");
    }
    DWORD exitCode{};
    if (!GetExitCodeProcess(process.get(), &exitCode))
    {
        return fail("GetExitCodeProcess");
    }
    return static_cast<int>(exitCode);
}
