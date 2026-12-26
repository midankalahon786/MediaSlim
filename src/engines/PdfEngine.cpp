#include "engines/PdfEngine.hpp"
#include "engines/ProcessRunner.hpp"

#include <chrono>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <cstdint>

#include "core/ToolPaths.hpp"
#include "core/AppPaths.hpp"

namespace fs = std::filesystem;

std::string PdfEngine::presetToGsSetting(Preset preset)
{
    switch (preset)
    {
    case Preset::Small:
        return "/screen";
    case Preset::Balanced:
        return "/ebook";
    case Preset::HighQuality:
        return "/printer";
    }
    return "/ebook";
}

std::string resolveQpdfExe()
{
#ifdef _WIN32
    const fs::path fallbackQpdf = R"(C:\Program Files\qpdf\bin\qpdf.exe)";
    if (fs::exists(fallbackQpdf))
    {
        return fallbackQpdf.string();
    }
    return "qpdf.exe";
#else
    return "qpdf";
#endif
}

std::string PdfEngine::makeOutputPath(const std::string &baseName,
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

    fs::path outDir = AppPaths::outputDir() / monthDir.str() / "pdfs";
    fs::create_directories(outDir);

    fs::path candidate = outDir / (baseName + "_" + suffix + ".pdf");
    int counter = 1;
    while (fs::exists(candidate))
    {
        candidate = outDir / (baseName + "_" + suffix + "_" + std::to_string(counter++) + ".pdf");
    }
    return candidate.string();
}

ProcessResult PdfEngine::compress(const std::string &inputPath, Preset preset)
{
    fs::path in(inputPath);
    if (!fs::exists(in))
    {
        return {false, -1, "Input file does not exist.", ""};
    }

    std::string outPath = makeOutputPath(in.stem().string(), "compressed");

#ifdef _WIN32
    const std::string gsExe = "gswin64c";
#else
    const std::string gsExe = "gs";
#endif

    std::vector<std::string> args = {
        "-sDEVICE=pdfwrite",
        "-dCompatibilityLevel=1.4",
        "-dPDFSETTINGS=" + presetToGsSetting(preset),
        "-dColorConversionStrategy=/LeaveColorUnchanged",
        "-dNOPAUSE",
        "-dQUIET",
        "-dBATCH",
        "-sOutputFile=" + outPath,
        inputPath};

    ProcessResult res = ProcessRunner::run(ToolPaths::ghostscript(), args);
    res.outputPath = outPath;
    if (res.success)
    {
        res.output.clear();
    }
    return res;
}

ProcessResult PdfEngine::merge(const std::vector<std::string> &inputPaths)
{
    if (inputPaths.size() < 2)
    {
        return {false, -1, "Select at least 2 PDF files to merge.", ""};
    }
    

    fs::path first(inputPaths.front());
    std::string outPath = makeOutputPath(first.stem().string(), "merged");

    std::vector<std::string> args = {"--empty", "--pages"};
    for (const auto &p : inputPaths)
    {
        args.push_back(p);
        args.push_back("1-z");
    }
    args.push_back("--");
    args.push_back(outPath);

    ProcessResult res = ProcessRunner::run(resolveQpdfExe(), args);
    res.outputPath = outPath;
    return res;
}
ProcessResult PdfEngine::reduceToTargetSize(const std::string &inputPath, int64_t targetBytes)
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

    std::string outPath = makeOutputPath(in.stem().string(), "target");

    std::error_code ec;
    int64_t inputSize = static_cast<int64_t>(fs::file_size(in, ec));
    if (inputSize <= targetBytes)
    {
        fs::copy_file(in, outPath, fs::copy_options::overwrite_existing, ec);
        return {true, 0, "PDF was already smaller than target size.", outPath};
    }

#ifdef _WIN32
    const std::string gsExe = "gswin64c";
#else
    const std::string gsExe = "gs";
#endif

    // Ordered from highest quality (index 0) to smallest size (last index)
    struct PdfProfile
    {
        int dpi;
        int jpegQ;
    };
    const std::vector<PdfProfile> profiles = {
        {300, 85}, {220, 75}, {150, 65}, {120, 55}, {100, 45}, {80, 35}, {65, 28}, {50, 20}};

    fs::path tempBest = fs::temp_directory_path() / "mediaslim_pdf_best.pdf";
    fs::path tempTry = fs::temp_directory_path() / "mediaslim_pdf_try.pdf";
    fs::remove(tempBest, ec);
    fs::remove(tempTry, ec);

    bool foundUnderTarget = false;
    int64_t bestSize = 0;

    int lo = 0;
    int hi = static_cast<int>(profiles.size()) - 1;

    while (lo <= hi)
    {
        int mid = (lo + hi) / 2;
        const auto &prof = profiles[static_cast<size_t>(mid)];
        std::string dpiStr = std::to_string(prof.dpi);

        std::vector<std::string> args = {
            "-sDEVICE=pdfwrite",
            "-dCompatibilityLevel=1.4",
            "-dNOPAUSE",
            "-dQUIET",
            "-dBATCH",
            "-dDownsampleColorImages=true",
            "-dColorImageDownsampleType=/Bicubic",
            "-dColorImageResolution=" + dpiStr,
            "-dDownsampleGrayImages=true",
            "-dGrayImageDownsampleType=/Bicubic",
            "-dGrayImageResolution=" + dpiStr,
            "-dDownsampleMonoImages=true",
            "-dMonoImageResolution=" + dpiStr,
            "-dAutoFilterColorImages=false",
            "-dColorImageFilter=/DCTEncode",
            "-dJPEGQ=" + std::to_string(prof.jpegQ),
            "-dSubsetFonts=true",
            "-dCompressFonts=true",
            "-dDetectDuplicateImages=true",
            "-dRemoveUnusedResources=true",
            "-sOutputFile=" + tempTry.string(),
            inputPath};

        ProcessResult r = ProcessRunner::run(gsExe, args);
        if (!r.success || !fs::exists(tempTry, ec))
        {
            fs::remove(tempTry, ec);
            fs::remove(tempBest, ec);

            fs::path tempQpdf = fs::temp_directory_path() / "mediaslim_pdf_qpdf.pdf";
            std::vector<std::string> qpdfArgs = {
                "--object-streams=generate",
                "--recompress-flate",
                "--compression-level=9",
                "--remove-unreferenced-resources=yes",
                outPath,
                tempQpdf.string()};

            ProcessResult qr = ProcessRunner::run(resolveQpdfExe(), qpdfArgs);
            if (qr.success && fs::exists(tempQpdf, ec))
            {
                int64_t qsz = static_cast<int64_t>(fs::file_size(tempQpdf, ec));
                if (qsz < bestSize)
                {
                    fs::copy_file(tempQpdf, outPath, fs::copy_options::overwrite_existing, ec);
                    bestSize = qsz;
                    if (bestSize <= targetBytes)
                    {
                        foundUnderTarget = true;
                    }
                }
            }
            fs::remove(tempQpdf, ec);
            return {false, r.exitCode, "Ghostscript failed: " + r.output, ""};
        }

        int64_t sz = static_cast<int64_t>(fs::file_size(tempTry, ec));
        if (sz <= targetBytes)
        {
            foundUnderTarget = true;
            bestSize = sz;
            fs::copy_file(tempTry, tempBest, fs::copy_options::overwrite_existing, ec);
            // Try a higher-quality profile (smaller index)
            hi = mid - 1;
        }
        else
        {
            if (!foundUnderTarget && (bestSize == 0 || sz < bestSize))
            {
                bestSize = sz;
                fs::copy_file(tempTry, tempBest, fs::copy_options::overwrite_existing, ec);
            }
            // Need stronger compression (larger index)
            lo = mid + 1;
        }
    }

    fs::remove(tempTry, ec);

    if (!fs::exists(tempBest, ec))
    {
        return {false, -1, "Failed to reduce PDF.", ""};
    }

    fs::copy_file(tempBest, outPath, fs::copy_options::overwrite_existing, ec);
    fs::remove(tempBest, ec);

    std::string note = foundUnderTarget
                           ? "Reduced to fit within target size."
                           : "Reached minimum practical DPI/quality; saved smallest possible version.";
    return {true, 0, note, outPath};
}