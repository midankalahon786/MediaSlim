#pragma once
#include <filesystem>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#endif

namespace AppPaths
{

    namespace fs = std::filesystem;

#ifdef _WIN32
    inline std::string wideToUtf8(const std::wstring &wstr)
    {
        if (wstr.empty())
            return {};
        int size = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), -1, nullptr, 0, nullptr, nullptr);
        if (size <= 0)
            return {};
        std::string out(static_cast<size_t>(size - 1), '\0');
        WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), -1, out.data(), size, nullptr, nullptr);
        return out;
    }

    inline fs::path knownFolder(REFKNOWNFOLDERID id)
    {
        PWSTR rawPath = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &rawPath)) && rawPath)
        {
            fs::path result(wideToUtf8(rawPath));
            CoTaskMemFree(rawPath);
            return result;
        }
        return fs::current_path();
    }

    inline fs::path exeDir()
    {
        wchar_t buf[MAX_PATH] = {};
        DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
        if (len > 0 && len < MAX_PATH)
        {
            return fs::path(wideToUtf8(buf)).parent_path();
        }
        return fs::current_path();
    }
#else
    inline fs::path exeDir()
    {
        return fs::current_path();
    }
#endif

    inline fs::path dataDir()
    {
#ifdef _WIN32
        fs::path dir = knownFolder(FOLDERID_Documents) / "MediaSlim";
#else
        fs::path dir = fs::current_path();
#endif
        std::error_code ec;
        fs::create_directories(dir, ec);
        return dir;
    }

    inline std::string historyDbPath()
    {
        return (dataDir() / "history.db").string();
    }

    inline fs::path outputDir()
    {
#ifdef _WIN32
        fs::path dir = knownFolder(FOLDERID_Downloads) / "MediaSlim";
#else
        fs::path dir = fs::current_path() / "output";
#endif
        std::error_code ec;
        fs::create_directories(dir, ec);
        return dir;
    }

    inline std::string ffmpegPath()
    {
        std::error_code ec;
        fs::path bundled = exeDir() / "tools" / "ffmpeg" / "ffmpeg.exe";
        if (fs::exists(bundled, ec))
            return bundled.string();
        return "ffmpeg";
    }

    inline std::string gsPath()
    {
        std::error_code ec;
        fs::path bundled = exeDir() / "tools" / "gs" / "gswin64c.exe";
        if (fs::exists(bundled, ec))
            return bundled.string();
        return "gswin64c";
    }

    inline std::string pandocPath()
    {
        std::error_code ec;
        fs::path bundled = exeDir() / "tools" / "pandoc" / "pandoc.exe";
        if (fs::exists(bundled, ec))
            return bundled.string();
        return "pandoc";
    }

} // namespace AppPaths