#include "engines/MediaEngine.hpp"
#include "engines/ProcessRunner.hpp"
#include "core/AppPaths.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace fs = std::filesystem;

namespace
{

    std::string toLower(std::string s)
    {
        std::transform(s.begin(), s.end(), s.begin(),
                       [](unsigned char c)
                       { return static_cast<char>(std::tolower(c)); });
        return s;
    }

    std::string escapeForConcat(const std::string &path)
    {
        std::string out;
        out.reserve(path.size());
        for (char c : path)
        {
            if (c == '\'')
                out += "'\\''";
            else if (c == '\\')
                out += '/';
            else
                out += c;
        }
        return out;
    }

} // namespace

bool MediaEngine::isVideoExtension(const std::string &extLower)
{
    return extLower == ".mp4" || extLower == ".mkv" || extLower == ".mov" ||
           extLower == ".avi" || extLower == ".webm" || extLower == ".wmv" ||
           extLower == ".m4v";
}

bool MediaEngine::isAudioExtension(const std::string &extLower)
{
    return extLower == ".mp3" || extLower == ".wav" || extLower == ".m4a" ||
           extLower == ".flac" || extLower == ".aac" || extLower == ".ogg" ||
           extLower == ".opus";
}

std::string MediaEngine::makeOutputPath(const std::string &baseName,
                                        const std::string &ext,
                                        const std::string &suffix)
{
    auto now = std::chrono::system_clock::now();
    std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &tt);
#else
    localtime_r(&tt, &tm);
#endif

    std::ostringstream monthDir;
    monthDir << std::put_time(&tm, "%Y-%m");

    fs::path outDir = AppPaths::outputDir() / monthDir.str() / "media";
    fs::create_directories(outDir);

    fs::path candidate = outDir / (baseName + "_" + suffix + ext);
    int counter = 1;
    while (fs::exists(candidate))
    {
        candidate = outDir / (baseName + "_" + suffix + "_" + std::to_string(counter++) + ext);
    }
    return candidate.string();
}

ProcessResult MediaEngine::compress(const std::string &inputPath, Preset preset)
{
    fs::path in(inputPath);
    if (!fs::exists(in))
    {
        return {false, -1, "Input file does not exist.", ""};
    }

    std::string ext = toLower(in.extension().string());
    bool isAudio = isAudioExtension(ext);
    std::string outExt = isAudio ? ".m4a" : ".mp4";
    std::string outPath = makeOutputPath(in.stem().string(), outExt, "compressed");

    std::vector<std::string> args = {"-y", "-i", inputPath};

    if (isAudio)
    {
        std::string bitrate = (preset == Preset::Small)      ? "96k"
                              : (preset == Preset::Balanced) ? "128k"
                                                             : "192k";
        args.push_back("-vn");
        args.push_back("-c:a");
        args.push_back("aac");
        args.push_back("-b:a");
        args.push_back(bitrate);
    }
    else
    {
        std::string crf = (preset == Preset::Small)      ? "28"
                          : (preset == Preset::Balanced) ? "23"
                                                         : "19";
        std::string audioBitrate = (preset == Preset::Small)      ? "96k"
                                   : (preset == Preset::Balanced) ? "128k"
                                                                  : "192k";

        args.push_back("-c:v");
        args.push_back("libx264");
        args.push_back("-crf");
        args.push_back(crf);
        args.push_back("-preset");
        args.push_back("medium");

        if (preset == Preset::Small)
        {
            args.push_back("-vf");
            args.push_back("scale=-2:'min(720,ih)'");
        }

        args.push_back("-c:a");
        args.push_back("aac");
        args.push_back("-b:a");
        args.push_back(audioBitrate);
        args.push_back("-movflags");
        args.push_back("+faststart");
    }

    args.push_back(outPath);

    ProcessResult res = ProcessRunner::run("ffmpeg", args);
    res.outputPath = outPath;
    return res;
}

ProcessResult MediaEngine::merge(const std::vector<std::string> &inputPaths)
{
    if (inputPaths.size() < 2)
    {
        return {false, -1, "Select at least 2 media files to merge.", ""};
    }

    fs::path first(inputPaths.front());
    std::string ext = toLower(first.extension().string());
    std::string outPath = makeOutputPath(first.stem().string(), ext, "merged");

    // Write temporary FFmpeg concat demuxer list
    fs::path listFile = fs::temp_directory_path() / "mediaslim_concat_list.txt";
    {
        std::ofstream ofs(listFile, std::ios::binary | std::ios::trunc);
        if (!ofs)
        {
            return {false, -1, "Could not create temporary concat list file.", ""};
        }
        for (const auto &p : inputPaths)
        {
            ofs << "file '" << escapeForConcat(p) << "'\n";
        }
    }

    std::vector<std::string> args = {
        "-y",
        "-f", "concat",
        "-safe", "0",
        "-i", listFile.string(),
        "-c", "copy",
        outPath};

    ProcessResult res = ProcessRunner::run("ffmpeg", args);
    std::error_code ec;
    fs::remove(listFile, ec);
    res.outputPath = outPath;
    return res;
}