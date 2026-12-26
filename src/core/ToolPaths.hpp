// src/core/ToolPaths.hpp
#pragma once
#include <filesystem>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace ToolPaths
{

    inline std::filesystem::path exeDir()
    {
#ifdef _WIN32
        wchar_t buf[MAX_PATH];
        DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
        return std::filesystem::path(std::wstring(buf, len)).parent_path();
#else
        return std::filesystem::current_path();
#endif
    }

    inline std::string resolve(const std::string &relativeBundledPath,
                               const std::string &fallbackOnPath)
    {
        namespace fs = std::filesystem;
        fs::path bundled = exeDir() / relativeBundledPath;
        if (fs::exists(bundled))
        {
            return bundled.string();
        }
        return fallbackOnPath;
    }

    inline std::string ffmpeg()
    {
        return resolve("tools/ffmpeg/ffmpeg.exe", "ffmpeg");
    }

    inline std::string qpdf()
    {
        return resolve("tools/qpdf/qpdf.exe", "qpdf");
    }

    inline std::string ghostscript()
    {
#ifdef _WIN32
        return resolve("tools/gs/gswin64c.exe", "gswin64c");
#else
        return "gs";
#endif
    }

} // namespace ToolPaths