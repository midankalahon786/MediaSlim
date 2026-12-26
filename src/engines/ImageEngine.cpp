#include "engines/ImageEngine.hpp"
#include "engines/ProcessRunner.hpp"
#include "core/AppPaths.hpp"

#include <algorithm>
#include <cstdint>
#include <cctype>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <vector>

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

} // namespace

bool ImageEngine::isImageExtension(const std::string &extLower)
{
    return extLower == ".jpg" || extLower == ".jpeg" || extLower == ".png" ||
           extLower == ".webp" || extLower == ".bmp" || extLower == ".tif" ||
           extLower == ".tiff";
}

std::string ImageEngine::makeOutputPath(const std::string &baseName,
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

    fs::path outDir = AppPaths::outputDir() / monthDir.str() / "images";
    fs::create_directories(outDir);

    fs::path candidate = outDir / (baseName + "_" + suffix + ext);
    int counter = 1;
    while (fs::exists(candidate))
    {
        candidate = outDir / (baseName + "_" + suffix + "_" + std::to_string(counter++) + ext);
    }
    return candidate.string();
}

ProcessResult ImageEngine::compress(const std::string &inputPath, Preset preset)
{
    fs::path in(inputPath);
    if (!fs::exists(in))
    {
        return {false, -1, "Input file does not exist.", ""};
    }

    std::string ext = toLower(in.extension().string());
    // Save BMP/TIFF as compressed JPEG for actual space savings
    std::string outExt = (ext == ".bmp" || ext == ".tif" || ext == ".tiff") ? ".jpg" : ext;
    std::string outPath = makeOutputPath(in.stem().string(), outExt, "compressed");

    std::vector<std::string> args = {"-y", "-i", inputPath};

    // Resize only if wider than cap (never upscale)
    if (preset == Preset::Small)
    {
        args.push_back("-vf");
        args.push_back("scale='min(1280,iw)':-2");
    }
    else if (preset == Preset::Balanced)
    {
        args.push_back("-vf");
        args.push_back("scale='min(1920,iw)':-2");
    }

    // Format-specific quality mapping
    if (outExt == ".webp")
    {
        std::string q = (preset == Preset::Small)      ? "60"
                        : (preset == Preset::Balanced) ? "78"
                                                       : "90";
        args.push_back("-q:v");
        args.push_back(q);
    }
    else if (outExt == ".png")
    {
        std::string lvl = (preset == Preset::Small)      ? "9"
                          : (preset == Preset::Balanced) ? "6"
                                                         : "3";
        args.push_back("-compression_level");
        args.push_back(lvl);
    }
    else
    {
        // JPEG: lower q:v = higher quality (2..31)
        std::string q = (preset == Preset::Small)      ? "12"
                        : (preset == Preset::Balanced) ? "6"
                                                       : "3";
        args.push_back("-q:v");
        args.push_back(q);
    }

    args.push_back(outPath);

    ProcessResult res = ProcessRunner::run("ffmpeg", args);
    res.outputPath = outPath;
    return res;
}

ProcessResult ImageEngine::reduceToTargetSize(const std::string &inputPath, int64_t targetBytes)
{
    fs::path in(inputPath);
    if (!fs::exists(in))
    {
        return {false, -1, "Input file does not exist.", ""};
    }
    if (targetBytes <= 0)
    {
        return {false, -1, "Target size must be greater than 0.", ""};
    }

    std::string ext = toLower(in.extension().string());
    std::string outExt = (ext == ".webp") ? ".webp" : ".jpg";
    std::string outPath = makeOutputPath(in.stem().string(), outExt, "target");

    std::error_code ec;
    int64_t inputSize = static_cast<int64_t>(fs::file_size(in, ec));
    if (inputSize <= targetBytes)
    {
        fs::copy_file(in, outPath, fs::copy_options::overwrite_existing, ec);
        return {true, 0, "File was already smaller than target size.", outPath};
    }

    fs::path tempBest = fs::temp_directory_path() / ("mediaslim_img_best" + outExt);
    fs::path tempTry = fs::temp_directory_path() / ("mediaslim_img_try" + outExt);
    fs::remove(tempBest, ec);
    fs::remove(tempTry, ec);

    bool foundUnderTarget = false;
    int64_t bestSize = 0;

    auto runAttempt = [&](int q, int maxWidth) -> int64_t
    {
        std::vector<std::string> args = {"-y", "-i", inputPath};
        if (maxWidth > 0)
        {
            args.push_back("-vf");
            args.push_back("scale='min(" + std::to_string(maxWidth) + ",iw)':-2");
        }
        args.push_back("-q:v");
        args.push_back(std::to_string(q));
        args.push_back(tempTry.string());

        ProcessResult r = ProcessRunner::run("ffmpeg", args);
        if (!r.success || !fs::exists(tempTry, ec))
            return -1;
        return static_cast<int64_t>(fs::file_size(tempTry, ec));
    };

    // Pass 1: Binary search quality at original resolution (then downscale if needed)
    const std::vector<int> widths = {0, 1600, 1280, 960, 720, 480};
    for (int maxW : widths)
    {
        int lo = (outExt == ".webp") ? 10 : 2;  // JPEG: lower q = better quality
        int hi = (outExt == ".webp") ? 90 : 31; // WebP: higher q = better quality

        for (int iter = 0; iter < 5 && lo <= hi; ++iter)
        {
            int mid = (lo + hi) / 2;
            int64_t sz = runAttempt(mid, maxW);
            if (sz < 0)
                break;

            if (sz <= targetBytes)
            {
                foundUnderTarget = true;
                bestSize = sz;
                fs::copy_file(tempTry, tempBest, fs::copy_options::overwrite_existing, ec);
                // Try higher quality while staying under target
                if (outExt == ".webp")
                    lo = mid + 1;
                else
                    hi = mid - 1;
            }
            else
            {
                if (!foundUnderTarget && (bestSize == 0 || sz < bestSize))
                {
                    bestSize = sz;
                    fs::copy_file(tempTry, tempBest, fs::copy_options::overwrite_existing, ec);
                }
                // Need stronger compression
                if (outExt == ".webp")
                    hi = mid - 1;
                else
                    lo = mid + 1;
            }
        }
        if (foundUnderTarget)
            break;
    }

    fs::remove(tempTry, ec);

    if (!fs::exists(tempBest, ec))
    {
        return {false, -1, "Failed to reduce image with ffmpeg.", ""};
    }

    fs::copy_file(tempBest, outPath, fs::copy_options::overwrite_existing, ec);
    fs::remove(tempBest, ec);

    std::string note = foundUnderTarget
                           ? "Reduced to fit within target size."
                           : "Reached minimum practical quality; saved smallest possible version.";
    return {true, 0, note, outPath};
}