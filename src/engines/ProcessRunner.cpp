#include "engines/ProcessRunner.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <sstream>

namespace
{

    std::wstring utf8ToWide(const std::string &str)
    {
        if (str.empty())
            return {};
        int size = MultiByteToWideChar(CP_UTF8, 0, str.c_str(), -1, nullptr, 0);
        if (size <= 0)
            return {};
        std::wstring wide(static_cast<size_t>(size - 1), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, str.c_str(), -1, wide.data(), size);
        return wide;
    }

    std::wstring quoteArg(const std::wstring &arg)
    {
        if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos)
        {
            return arg;
        }
        std::wstring result = L"\"";
        for (size_t i = 0; i < arg.size(); ++i)
        {
            size_t backslashes = 0;
            while (i < arg.size() && arg[i] == L'\\')
            {
                ++i;
                ++backslashes;
            }
            if (i == arg.size())
            {
                result.append(backslashes * 2, L'\\');
                break;
            }
            if (arg[i] == L'"')
            {
                result.append(backslashes * 2 + 1, L'\\');
                result.push_back(L'"');
            }
            else
            {
                result.append(backslashes, L'\\');
                result.push_back(arg[i]);
            }
        }
        result.push_back(L'"');
        return result;
    }

} // namespace

ProcessResult ProcessRunner::run(const std::string &executable,
                                 const std::vector<std::string> &args)
{
    ProcessResult res;

    // Build full command line
    std::wstring cmdLine = quoteArg(utf8ToWide(executable));
    for (const auto &a : args)
    {
        cmdLine.push_back(L' ');
        cmdLine += quoteArg(utf8ToWide(a));
    }

    // Create pipe for stdout + stderr
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE readPipe = nullptr;
    HANDLE writePipe = nullptr;
    if (!CreatePipe(&readPipe, &writePipe, &sa, 0))
    {
        res.output = "Failed to create output pipe.";
        return res;
    }
    SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = writePipe;
    si.hStdError = writePipe;
    si.hStdInput = nullptr;

    PROCESS_INFORMATION pi{};
    BOOL ok = CreateProcessW(
        nullptr,
        cmdLine.data(),
        nullptr,
        nullptr,
        TRUE,
        CREATE_NO_WINDOW,
        nullptr,
        nullptr,
        &si,
        &pi);

    // Close write end in parent so ReadFile terminates when child exits
    CloseHandle(writePipe);

    if (!ok)
    {
        DWORD err = GetLastError();
        CloseHandle(readPipe);
        res.output = "Failed to launch '" + executable + "' (Windows error " + std::to_string(err) + "). Is it on PATH?";
        return res;
    }

    // Drain output pipe before waiting
    char buffer[4096];
    DWORD bytesRead = 0;
    while (ReadFile(readPipe, buffer, sizeof(buffer), &bytesRead, nullptr) && bytesRead > 0)
    {
        res.output.append(buffer, bytesRead);
    }
    CloseHandle(readPipe);

    WaitForSingleObject(pi.hProcess, INFINITE);

    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);

    res.exitCode = static_cast<int>(exitCode);
    res.success = (exitCode == 0);
    return res;
}

#else
// Non-Windows fallback (simple stub for later Linux/macOS builds)
#include <cstdlib>
ProcessResult ProcessRunner::run(const std::string &executable,
                                 const std::vector<std::string> &args)
{
    ProcessResult res;
    res.output = "ProcessRunner non-Windows implementation not added yet.";
    return res;
}
#endif