#pragma once
#include <string>
#include <sstream>
#include <tuple>
#include <algorithm>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#include <shellapi.h>
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "shell32.lib")
#endif

#ifndef MEDIASLIM_VERSION
#define MEDIASLIM_VERSION "1.0.1"
#endif

namespace UpdateChecker
{

    struct Result
    {
        bool ok = false;
        bool updateAvailable = false;
        std::string currentVersion = MEDIASLIM_VERSION;
        std::string latestVersion;
        std::string releaseUrl = "https://github.com/midankalahon786/MediaSlim/releases/latest";
        std::string error;
    };

    inline std::tuple<int, int, int> parseSemver(std::string v)
    {
        if (!v.empty() && (v[0] == 'v' || v[0] == 'V'))
            v.erase(0, 1);
        int major = 0, minor = 0, patch = 0;
        char dot1 = 0, dot2 = 0;
        std::istringstream iss(v);
        iss >> major;
        if (iss >> dot1 >> minor)
        {
            iss >> dot2 >> patch;
        }
        return {major, minor, patch};
    }

    inline std::string extractJsonString(const std::string &json, const std::string &key)
    {
        std::string needle = "\"" + key + "\"";
        size_t pos = json.find(needle);
        if (pos == std::string::npos)
            return {};
        pos = json.find(':', pos + needle.size());
        if (pos == std::string::npos)
            return {};
        pos = json.find('"', pos + 1);
        if (pos == std::string::npos)
            return {};
        size_t end = json.find('"', pos + 1);
        if (end == std::string::npos)
            return {};
        return json.substr(pos + 1, end - pos - 1);
    }

    inline Result checkLatestRelease()
    {
        Result res;
#ifndef _WIN32
        res.error = "Update check is currently Windows-only.";
        return res;
#else
        HINTERNET hSession = WinHttpOpen(
            L"MediaSlim-UpdateChecker/1.0",
            WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
            WINHTTP_NO_PROXY_NAME,
            WINHTTP_NO_PROXY_BYPASS,
            0);
        if (!hSession)
        {
            res.error = "Could not initialize network session.";
            return res;
        }

        WinHttpSetTimeouts(hSession, 4000, 4000, 4000, 4000);

        HINTERNET hConnect = WinHttpConnect(hSession, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
        if (!hConnect)
        {
            WinHttpCloseHandle(hSession);
            res.error = "Could not connect to GitHub.";
            return res;
        }

        HINTERNET hRequest = WinHttpOpenRequest(
            hConnect,
            L"GET",
            L"/repos/midankalahon786/MediaSlim/releases/latest",
            nullptr,
            WINHTTP_NO_REFERER,
            WINHTTP_DEFAULT_ACCEPT_TYPES,
            WINHTTP_FLAG_SECURE);
        if (!hRequest)
        {
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            res.error = "Could not create HTTP request.";
            return res;
        }

        // GitHub API requires a User-Agent header
        const wchar_t *headers = L"Accept: application/vnd.github+json\r\n";
        BOOL sent = WinHttpSendRequest(
            hRequest, headers, static_cast<DWORD>(-1),
            WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
        if (!sent || !WinHttpReceiveResponse(hRequest, nullptr))
        {
            WinHttpCloseHandle(hRequest);
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            res.error = "Failed to reach GitHub. Check your internet connection.";
            return res;
        }

        DWORD statusCode = 0;
        DWORD statusSize = sizeof(statusCode);
        WinHttpQueryHeaders(
            hRequest,
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX,
            &statusCode, &statusSize, WINHTTP_NO_HEADER_INDEX);

        if (statusCode != 200)
        {
            WinHttpCloseHandle(hRequest);
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            res.error = "GitHub returned HTTP " + std::to_string(statusCode) + ".";
            return res;
        }

        std::string body;
        DWORD bytesAvailable = 0;
        while (WinHttpQueryDataAvailable(hRequest, &bytesAvailable) && bytesAvailable > 0)
        {
            std::string chunk(bytesAvailable, '\0');
            DWORD bytesRead = 0;
            if (WinHttpReadData(hRequest, chunk.data(), bytesAvailable, &bytesRead))
            {
                chunk.resize(bytesRead);
                body += chunk;
            }
        }

        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);

        std::string tag = extractJsonString(body, "tag_name");
        std::string url = extractJsonString(body, "html_url");
        if (tag.empty())
        {
            res.error = "Could not parse latest release version.";
            return res;
        }

        res.ok = true;
        res.latestVersion = tag;
        if (!url.empty())
            res.releaseUrl = url;
        res.updateAvailable = parseSemver(tag) > parseSemver(res.currentVersion);
        return res;
#endif
    }

    inline void openUrl(const std::string &url)
    {
#ifdef _WIN32
        ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#endif
    }

} // namespace UpdateChecker