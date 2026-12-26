#pragma once
#include "core/TaskTypes.hpp"
#include "core/AppPaths.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <vector>
#include <fstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace ConvertEngine
{

    inline std::string lowerExt(const std::string &path)
    {
        std::string ext = fs::path(path).extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c)
                       { return static_cast<char>(std::tolower(c)); });
        return ext;
    }

    inline bool isDocumentExtension(const std::string &ext)
    {
        static const std::vector<std::string> exts = {
            ".pdf", ".doc", ".docx", ".odt", ".rtf",
            ".xls", ".xlsx", ".ods", ".csv",
            ".ppt", ".pptx", ".odp",
            ".txt", ".html", ".htm", ".md"};
        return std::find(exts.begin(), exts.end(), ext) != exts.end();
    }

    inline std::string findLibreOffice()
    {
#ifdef _WIN32
        const std::vector<std::string> candidates = {
            "C:\\Program Files\\LibreOffice\\program\\soffice.exe",
            "C:\\Program Files (x86)\\LibreOffice\\program\\soffice.exe"};
        std::error_code ec;
        for (const auto &c : candidates)
        {
            if (fs::exists(c, ec))
                return c;
        }
#endif
        return ""; // fallback: caller can check PATH or prompt user
    }

    inline std::string makeOutputPath(const std::string &inputPath, const std::string &targetExt)
    {
        fs::path in(inputPath);
        fs::path outDir = in.parent_path();
        std::string stem = in.stem().string();
        std::string ext = (!targetExt.empty() && targetExt[0] == '.') ? targetExt : ("." + targetExt);
        return (outDir / (stem + "_converted" + ext)).string();
    }

    inline ProcessResult runCommand(const std::string &cmd, const std::string &expectedOutput)
    {
        ProcessResult res;
        res.outputPath = expectedOutput;
#ifdef _WIN32
        std::string fullCmd = "cmd /c \"" + cmd + " 2>&1\"";
        FILE *pipe = _popen(fullCmd.c_str(), "r");
        if (!pipe)
        {
            res.success = false;
            res.output = "Failed to launch converter process.";
            return res;
        }
        char buffer[512];
        while (fgets(buffer, sizeof(buffer), pipe))
        {
            res.output += buffer;
        }
        int exitCode = _pclose(pipe);
        std::error_code ec;
        res.success = (exitCode == 0) && (expectedOutput.empty() || fs::exists(expectedOutput, ec));
#else
        res.success = false;
        res.output = "Currently implemented for Windows.";
#endif
        return res;
    }

    // 1. Image -> Image (uses bundled FFmpeg)
    inline ProcessResult convertImage(const std::string &inputPath,
                                      const std::string &ffmpegExe,
                                      const std::string &targetFormat)
    {
        std::string outPath = makeOutputPath(inputPath, targetFormat);
        std::string cmd = "\"" + ffmpegExe + "\" -y -i \"" + inputPath + "\" \"" + outPath + "\"";
        return runCommand(cmd, outPath);
    }

    // 2. PDF -> PNG / JPG pages (uses bundled Ghostscript)
    inline ProcessResult pdfToImages(const std::string &inputPath,
                                     const std::string &gsExe,
                                     const std::string &targetFormat)
    {
        fs::path in(inputPath);
        std::string stem = in.stem().string();
        std::string outPattern = (in.parent_path() / (stem + "_page_%03d." + targetFormat)).string();
        std::string device = (targetFormat == "png") ? "png16m" : "jpeg";

        std::string cmd = "\"" + gsExe + "\" -dSAFER -dBATCH -dNOPAUSE -r150 "
                                         "-sDEVICE=" +
                          device + " "
                                   "-sOutputFile=\"" +
                          outPattern + "\" "
                                       "\"" +
                          inputPath + "\"";
        ProcessResult res = runCommand(cmd, "");
        res.outputPath = (in.parent_path() / (stem + "_page_001." + targetFormat)).string();
        std::error_code ec;
        res.success = res.success || fs::exists(res.outputPath, ec);
        return res;
    }

    // 3. PDF -> TXT (uses bundled Ghostscript)
    inline ProcessResult pdfToText(const std::string &inputPath, const std::string &gsExe)
    {
        std::string outPath = makeOutputPath(inputPath, "txt");
        std::string cmd = "\"" + gsExe + "\" -dSAFER -dBATCH -dNOPAUSE "
                                         "-sDEVICE=txtwrite "
                                         "-sOutputFile=\"" +
                          outPath + "\" "
                                    "\"" +
                          inputPath + "\"";
        return runCommand(cmd, outPath);
    }

    // 4. Document <-> Document / PDF (uses LibreOffice headless if installed)
    inline ProcessResult convertDocument(const std::string &inputPath,
                                         const std::string &targetFormat,
                                         const std::string &pandocExe,
                                         const std::string &gsExe)
    {
        ProcessResult res;
        fs::path in(inputPath);
        std::string ext = lowerExt(inputPath);
        std::string outPath = makeOutputPath(inputPath, targetFormat);
        res.outputPath = outPath;

        std::string sourceForPandoc = inputPath;
        bool isTempTxt = false;
        std::error_code ec;

        // Pandoc cannot read PDFs directly: extract text via Ghostscript first
        if (ext == ".pdf")
        {
            fs::path tmpTxt = fs::temp_directory_path(ec) / ("mediaslim_pdf2doc_" + in.stem().string() + ".txt");
            sourceForPandoc = tmpTxt.string();
            isTempTxt = true;

            std::string gsCmd = "\"" + gsExe + "\" -dSAFER -dBATCH -dNOPAUSE "
                                               "-sDEVICE=txtwrite "
                                               "-sOutputFile=\"" +
                                sourceForPandoc + "\" "
                                                  "\"" +
                                inputPath + "\"";
            ProcessResult gsRes = runCommand(gsCmd, sourceForPandoc);
            if (!gsRes.success)
            {
                res.success = false;
                res.output = "Failed to extract text from PDF:\n" + gsRes.output;
                return res;
            }
        }

        std::string cmd = "\"" + pandocExe + "\" \"" + sourceForPandoc + "\" -o \"" + outPath + "\"";
        res = runCommand(cmd, outPath);

        if (isTempTxt)
        {
            fs::remove(sourceForPandoc, ec);
        }

        if (!res.success && res.output.find("pdflatex") != std::string::npos)
        {
            res.output += "\n(Pandoc requires a PDF engine like MiKTeX or wkhtmltopdf to export PDF files.)";
        }
        return res;
    }

    inline bool readJpegDimensions(const std::vector<unsigned char> &data,
                                   int &width, int &height, int &components)
    {
        if (data.size() < 4 || data[0] != 0xFF || data[1] != 0xD8)
            return false;

        size_t i = 2;
        while (i + 3 < data.size())
        {
            if (data[i] != 0xFF)
            {
                ++i;
                continue;
            }
            while (i < data.size() && data[i] == 0xFF)
                ++i;
            if (i >= data.size())
                break;

            unsigned char marker = data[i++];
            if (marker == 0xD9 || marker == 0xDA)
                break; // EOI or SOS
            if (marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7))
                continue;

            if (i + 1 >= data.size())
                break;
            size_t segLen = (static_cast<size_t>(data[i]) << 8) | data[i + 1];
            if (segLen < 2 || i + segLen > data.size())
                break;

            if (marker == 0xC0 || marker == 0xC1 || marker == 0xC2)
            {
                if (segLen >= 8)
                {
                    height = (static_cast<int>(data[i + 3]) << 8) | data[i + 4];
                    width = (static_cast<int>(data[i + 5]) << 8) | data[i + 6];
                    components = data[i + 7];
                    return width > 0 && height > 0;
                }
                return false;
            }
            i += segLen;
        }
        return false;
    }

    inline std::vector<unsigned char> readBinaryFile(const std::string &path)
    {
        std::ifstream in(path, std::ios::binary | std::ios::ate);
        if (!in)
            return {};
        std::streamsize sz = in.tellg();
        if (sz <= 0)
            return {};
        in.seekg(0, std::ios::beg);
        std::vector<unsigned char> buf(static_cast<size_t>(sz));
        in.read(reinterpret_cast<char *>(buf.data()), sz);
        return buf;
    }

    // 5. Image(s) -> single- or multi-page PDF (pure C++ + bundled FFmpeg for non-JPEG)
    inline ProcessResult imagesToPdf(const std::vector<std::string> &imagePaths,
                                     const std::string &ffmpegExe)
    {
        ProcessResult res;
        if (imagePaths.empty())
        {
            res.success = false;
            res.output = "No image files provided.";
            return res;
        }

        fs::path first(imagePaths.front());
        std::string outPath = (first.parent_path() / (first.stem().string() + "_images.pdf")).string();
        res.outputPath = outPath;

        struct EmbeddedImage
        {
            std::vector<unsigned char> bytes;
            int w = 0;
            int h = 0;
            int comps = 3;
        };

        std::vector<EmbeddedImage> images;
        std::error_code ec;

        for (size_t idx = 0; idx < imagePaths.size(); ++idx)
        {
            const std::string &src = imagePaths[idx];
            std::string ext = lowerExt(src);
            std::string jpgPath = src;
            bool isTemp = false;

            if (ext != ".jpg" && ext != ".jpeg")
            {
                fs::path tmp = fs::temp_directory_path(ec) /
                               ("mediaslim_img2pdf_" + std::to_string(idx) + ".jpg");
                jpgPath = tmp.string();
                isTemp = true;
                std::string cmd = "\"" + ffmpegExe + "\" -y -i \"" + src + "\" -q:v 2 \"" + jpgPath + "\"";
                ProcessResult conv = runCommand(cmd, jpgPath);
                if (!conv.success)
                {
                    res.success = false;
                    res.output = "Failed to prepare image for PDF: " + src + "\n" + conv.output;
                    return res;
                }
            }

            EmbeddedImage img;
            img.bytes = readBinaryFile(jpgPath);
            if (isTemp)
                fs::remove(jpgPath, ec);

            if (img.bytes.empty() || !readJpegDimensions(img.bytes, img.w, img.h, img.comps))
            {
                res.success = false;
                res.output = "Could not read JPEG data for: " + src;
                return res;
            }
            images.push_back(std::move(img));
        }

        std::ofstream out(outPath, std::ios::binary);
        if (!out)
        {
            res.success = false;
            res.output = "Could not create output PDF: " + outPath;
            return res;
        }

        std::vector<std::streamoff> offsets;
        offsets.push_back(0); // obj 0 unused

        out << "%PDF-1.4\n%\xE2\xE3\xCF\xD3\n";

        // Obj 1: Catalog
        offsets.push_back(out.tellp());
        out << "1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n";

        // Obj 2: Pages
        std::string kids;
        for (size_t i = 0; i < images.size(); ++i)
        {
            int pageObj = 3 + static_cast<int>(i) * 3 + 2;
            if (i > 0)
                kids += " ";
            kids += std::to_string(pageObj) + " 0 R";
        }
        offsets.push_back(out.tellp());
        out << "2 0 obj\n<< /Type /Pages /Kids [ " << kids << " ] /Count "
            << images.size() << " >>\nendobj\n";

        // For each image: Image XObject, Content stream, Page
        for (size_t i = 0; i < images.size(); ++i)
        {
            const auto &img = images[i];
            int imgObj = 3 + static_cast<int>(i) * 3;
            int contentObj = imgObj + 1;
            int pageObj = imgObj + 2;

            const char *cs = (img.comps == 1)   ? "/DeviceGray"
                             : (img.comps == 4) ? "/DeviceCMYK"
                                                : "/DeviceRGB";

            offsets.push_back(out.tellp());
            out << imgObj << " 0 obj\n"
                << "<< /Type /XObject /Subtype /Image /Width " << img.w
                << " /Height " << img.h
                << " /ColorSpace " << cs
                << " /BitsPerComponent 8 /Filter /DCTDecode /Length "
                << img.bytes.size() << " >>\nstream\n";
            out.write(reinterpret_cast<const char *>(img.bytes.data()),
                      static_cast<std::streamsize>(img.bytes.size()));
            out << "\nendstream\nendobj\n";

            std::string content = "q\n" + std::to_string(img.w) + " 0 0 " +
                                  std::to_string(img.h) + " 0 0 cm\n/Im0 Do\nQ\n";
            offsets.push_back(out.tellp());
            out << contentObj << " 0 obj\n<< /Length " << content.size()
                << " >>\nstream\n"
                << content << "endstream\nendobj\n";

            offsets.push_back(out.tellp());
            out << pageObj << " 0 obj\n"
                << "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 " << img.w << " " << img.h << "] "
                << "/Resources << /XObject << /Im0 " << imgObj << " 0 R >> >> "
                << "/Contents " << contentObj << " 0 R >>\nendobj\n";
        }

        std::streamoff xrefPos = out.tellp();
        out << "xref\n0 " << offsets.size() << "\n";
        out << "0000000000 65535 f \n";
        for (size_t i = 1; i < offsets.size(); ++i)
        {
            char line[32];
            std::snprintf(line, sizeof(line), "%010lld 00000 n \n",
                          static_cast<long long>(offsets[i]));
            out << line;
        }
        out << "trailer\n<< /Size " << offsets.size() << " /Root 1 0 R >>\n"
            << "startxref\n"
            << xrefPos << "\n%%EOF\n";

        res.success = out.good();
        res.output = res.success ? "" : "Failed while writing PDF file.";
        return res;
    }

} // namespace ConvertEngine