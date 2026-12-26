#if defined(_WIN32) && defined(_DEBUG)
#define _CRTDBG_MAP_ALLOC
#include <cstdlib>
#include <crtdbg.h>
#endif

#include <FL/Fl.H>
#include <FL/Fl_Window.H>
#include <FL/Fl_Tabs.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Progress.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/fl_ask.H>

#include "core/TaskTypes.hpp"
#include "engines/PdfEngine.hpp"
#include "engines/ImageEngine.hpp"
#include "engines/MediaEngine.hpp"
#include "engines/ConvertEngine.hpp"
#include "storage/HistoryDB.hpp"
#include "ui/RecentFilesTable.hpp"
#include "ui/FileDropList.hpp"
#include "core/AppPaths.hpp"
#include "core/UpdateChecker.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#endif

namespace fs = std::filesystem;

namespace
{

    std::string lowerExt(const std::string &path)
    {
        std::string ext = fs::path(path).extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c)
                       { return static_cast<char>(std::tolower(c)); });
        return ext;
    }

    std::string detectFileType(const std::string &path)
    {
        std::string ext = lowerExt(path);
        if (ext == ".pdf")
            return "pdf";
        if (ImageEngine::isImageExtension(ext))
            return "image";
        if (MediaEngine::isVideoExtension(ext))
            return "video";
        if (MediaEngine::isAudioExtension(ext))
            return "audio";
        if (ConvertEngine::isDocumentExtension(ext))
            return "document";
        return "unknown";
    }

    int64_t totalFileSize(const std::vector<std::string> &paths)
    {
        int64_t sum = 0;
        std::error_code ec;
        for (const auto &p : paths)
        {
            if (fs::exists(p, ec))
                sum += static_cast<int64_t>(fs::file_size(p, ec));
        }
        return sum;
    }

    std::string joinPaths(const std::vector<std::string> &paths)
    {
        std::string out;
        for (size_t i = 0; i < paths.size(); ++i)
        {
            if (i > 0)
                out += "; ";
            out += paths[i];
        }
        return out;
    }

#ifdef _WIN32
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
#endif

    void openFileInOS(const std::string &path)
    {
#ifdef _WIN32
        std::wstring wp = utf8ToWide(path);
        ShellExecuteW(nullptr, L"open", wp.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
        (void)path;
#endif
    }

    void openFolderSelecting(const std::string &path)
    {
#ifdef _WIN32
        std::wstring arg = L"/select,\"" + utf8ToWide(path) + L"\"";
        ShellExecuteW(nullptr, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL);
#else
        (void)path;
#endif
    }

} // namespace

struct AppState
{
    std::vector<std::string> selectedFiles;
    std::atomic<bool> isBusy{false};
    HistoryDB db{AppPaths::historyDbPath()};

    FileDropList *fileList = nullptr;
    Fl_Choice *actionChoice = nullptr;
    Fl_Choice *presetChoice = nullptr;
    Fl_Button *runBtn = nullptr;
    Fl_Button *addFilesBtn = nullptr;

    Fl_Input *searchInput = nullptr;
    Fl_Choice *filterChoice = nullptr;
    RecentFilesTable *recentTable = nullptr;

    Fl_Input *targetSizeInput = nullptr;
    Fl_Choice *targetUnitChoice = nullptr;
    Fl_Choice *convertFormatChoice = nullptr;

    Fl_Progress *progress = nullptr;
    Fl_Box *statusBox = nullptr;
    std::string activeJobLabel;
    std::chrono::steady_clock::time_point jobStartTime;
};

static void addFilePaths(AppState *app, const std::vector<std::string> &paths)
{
    if (app->isBusy)
        return;
    for (const auto &p : paths)
    {
        if (detectFileType(p) == "unknown")
            continue;
        app->selectedFiles.push_back(p);
        app->fileList->add(p.c_str());
    }
}

static void refreshRecentTable(AppState *app)
{
    std::string search = app->searchInput ? app->searchInput->value() : "";
    std::string typeFilter = "All";
    if (app->filterChoice)
    {
        const char *txt = app->filterChoice->text();
        if (txt)
            typeFilter = txt;
    }
    app->recentTable->setEntries(app->db.query(search, typeFilter));
}

struct JobFinishedData
{
    AppState *app = nullptr;
    ProcessResult result;
    HistoryEntry entry;
    std::string label;
};

static std::string formatElapsed(double seconds)
{
    int total = static_cast<int>(seconds);
    int mins = total / 60;
    int secs = total % 60;
    char buf[32];
    if (mins > 0)
        std::snprintf(buf, sizeof(buf), "%dm %02ds", mins, secs);
    else
        std::snprintf(buf, sizeof(buf), "%ds", secs);
    return buf;
}

static void onProgressTick(void *userdata)
{
    auto *app = static_cast<AppState *>(userdata);
    if (!app->isBusy)
        return;

    double elapsed = std::chrono::duration<double>(
                         std::chrono::steady_clock::now() - app->jobStartTime)
                         .count();

    // Smoothly approach 92% without stalling at 50%
    double pct = 92.0 * (1.0 - std::exp(-elapsed / 12.0));
    if (pct < 5.0)
        pct = 5.0;

    app->progress->value(pct);

    char barLabel[96];
    std::snprintf(barLabel, sizeof(barLabel), "%s  (%.0f%%)", app->activeJobLabel.c_str(), pct);
    app->progress->copy_label(barLabel);

    std::string status = "Working... Elapsed: " + formatElapsed(elapsed);
    app->statusBox->copy_label(status.c_str());
    app->statusBox->redraw();

    Fl::repeat_timeout(0.25, onProgressTick, app);
}

static void startProgressUI(AppState *app, const std::string &jobLabel, const std::string &fileSummary)
{
    app->isBusy = true;
    app->activeJobLabel = jobLabel;
    app->jobStartTime = std::chrono::steady_clock::now();
    app->runBtn->deactivate();
    app->addFilesBtn->deactivate();

    app->progress->value(5.0);
    app->progress->copy_label((jobLabel + "  (5%)").c_str());

    if (app->statusBox)
    {
        app->statusBox->copy_label(("Processing: " + fileSummary + "  |  Elapsed: 0s").c_str());
    }

    Fl::add_timeout(0.25, onProgressTick, app);
}

static void onJobFinished(void *data)
{
    auto *info = static_cast<JobFinishedData *>(data);
    AppState *app = info->app;

    Fl::remove_timeout(onProgressTick, app);
    double elapsed = std::chrono::duration<double>(
                         std::chrono::steady_clock::now() - app->jobStartTime)
                         .count();

    app->isBusy = false;
    app->runBtn->activate();
    app->addFilesBtn->activate();

    if (info->result.success)
    {
        std::error_code ec;
        if (fs::exists(info->entry.outputPath, ec))
        {
            info->entry.finalSize = static_cast<int64_t>(fs::file_size(info->entry.outputPath, ec));
        }
        app->db.insert(info->entry);
        refreshRecentTable(app);

        app->progress->value(100.0);
        app->progress->copy_label("Done (100%)");

        std::string saved = HistoryDB::formatSavings(info->entry.originalSize, info->entry.finalSize);
        std::string status = "Done in " + formatElapsed(elapsed) + "  |  " + saved;
        app->statusBox->copy_label(status.c_str());

        std::string msg = info->label + " complete in " + formatElapsed(elapsed) + "!\n" +
                          saved + "\n\nSaved to:\n" + info->result.outputPath;

        int choice = fl_choice("%s", "OK", "Open Folder", nullptr, msg.c_str());
        if (choice == 1)
        {
            openFolderSelecting(info->result.outputPath);
        }
    }
    else
    {
        app->progress->value(0.0);
        app->progress->copy_label("Failed");
        app->statusBox->copy_label(("Failed after " + formatElapsed(elapsed)).c_str());

        // Show only the tail of the log where FFmpeg/GS/QPDF/LibreOffice print the actual error
        std::string err = info->result.output;
        if (err.size() > 600)
        {
            err = "...\n" + err.substr(err.size() - 600);
        }
        std::string msg = info->label + " failed:\n" + err;
        fl_alert("%s", msg.c_str());
    }

    delete info;
}

static Preset selectedPreset(Fl_Choice *choice)
{
    switch (choice->value())
    {
    case 0:
        return Preset::Small;
    case 1:
        return Preset::Balanced;
    case 2:
        return Preset::HighQuality;
    default:
        return Preset::Balanced;
    }
}

static std::string presetName(Preset p)
{
    switch (p)
    {
    case Preset::Small:
        return "small";
    case Preset::Balanced:
        return "balanced";
    case Preset::HighQuality:
        return "high";
    }
    return "balanced";
}

static void onAddFiles(Fl_Widget *, void *userdata)
{
    auto *app = static_cast<AppState *>(userdata);

    Fl_Native_File_Chooser chooser;
    chooser.title("Select PDF, Document, Image, Video, or Audio Files");
    chooser.type(Fl_Native_File_Chooser::BROWSE_MULTI_FILE);
    chooser.filter(
        "Supported Files\t*.{pdf,doc,docx,odt,rtf,xls,xlsx,ods,csv,ppt,pptx,odp,txt,html,htm,md,jpg,jpeg,png,webp,bmp,tif,tiff,mp4,mkv,mov,avi,webm,wmv,m4v,mp3,wav,m4a,flac,aac,ogg,opus}\n"
        "Documents\t*.{pdf,doc,docx,odt,rtf,xls,xlsx,ods,csv,ppt,pptx,odp,txt,html,htm,md}\n"
        "PDF Files\t*.pdf\n"
        "Images\t*.{jpg,jpeg,png,webp,bmp,tif,tiff}\n"
        "Video\t*.{mp4,mkv,mov,avi,webm,wmv,m4v}\n"
        "Audio\t*.{mp3,wav,m4a,flac,aac,ogg,opus}");

    if (chooser.show() == 0)
    {
        std::vector<std::string> paths;
        for (int i = 0; i < chooser.count(); ++i)
        {
            paths.emplace_back(chooser.filename(i));
        }
        addFilePaths(app, paths);
    }
}

static void onActionChanged(Fl_Widget *, void *userdata)
{
    auto *app = static_cast<AppState *>(userdata);
    int act = app->actionChoice->value();
    bool isTarget = (act == 2);
    bool isConvert = (act == 3);

    if (isTarget || isConvert)
        app->presetChoice->deactivate();
    else
        app->presetChoice->activate();

    if (isTarget)
    {
        app->targetSizeInput->activate();
        app->targetUnitChoice->activate();
    }
    else
    {
        app->targetSizeInput->deactivate();
        app->targetUnitChoice->deactivate();
    }

    if (isConvert)
        app->convertFormatChoice->activate();
    else
        app->convertFormatChoice->deactivate();
}

static void onClearFiles(Fl_Widget *, void *userdata)
{
    auto *app = static_cast<AppState *>(userdata);
    if (app->isBusy)
        return;
    app->selectedFiles.clear();
    app->fileList->clear();
}

static void onRun(Fl_Widget *, void *userdata)
{
    auto *app = static_cast<AppState *>(userdata);
    if (app->isBusy)
        return;

    if (app->selectedFiles.empty())
    {
        fl_alert("Please add or drag-and-drop at least one file first.");
        return;
    }

    int action = app->actionChoice->value(); // 0 = Compress, 1 = Merge, 2 = Target Size, 3 = Convert
    Preset preset = selectedPreset(app->presetChoice);
    std::vector<std::string> files = app->selectedFiles;
    std::string type = detectFileType(files.front());

    // Action 3: Convert
    if (action == 3)
    {
        const char *fmtTxt = app->convertFormatChoice->text();
        std::string targetFmt = fmtTxt ? fmtTxt : "pdf";
        bool targetIsImage = (targetFmt == "png" || targetFmt == "jpg" ||
                              targetFmt == "webp" || targetFmt == "bmp" ||
                              targetFmt == "tiff");

        if (type == "video" || type == "audio")
        {
            fl_alert("Convert currently supports PDF, Document, and Image files.");
            return;
        }
        if (type == "image" && !targetIsImage && targetFmt != "pdf")
        {
            fl_alert("Image files can be converted to pdf, png, jpg, webp, bmp, or tiff.");
            return;
        }

        std::string fileName = fs::path(files.front()).filename().string();
        startProgressUI(app, "Converting " + type + " to " + targetFmt + "...", fileName);

        std::thread([app, type, targetFmt, targetIsImage, files = std::move(files)]()
                    {
            auto *done = new JobFinishedData{};
            done->app = app;
            done->entry.fileType = type;
            done->entry.operation = "convert";
            done->entry.preset = "to-" + targetFmt;
            done->entry.createdAt = HistoryDB::currentTimestamp();
            done->entry.originalPath = files.front();
            done->entry.originalSize = (type == "image" && targetFmt == "pdf")
                                           ? totalFileSize(files)
                                           : totalFileSize({files.front()});
            done->label = "Convert to " + targetFmt;

            if (type == "image" && targetFmt == "pdf")
            {
                done->result = ConvertEngine::imagesToPdf(files, AppPaths::ffmpegPath());
            }
            else if (type == "image" && targetIsImage)
            {
                done->result = ConvertEngine::convertImage(
                    files.front(), AppPaths::ffmpegPath(), targetFmt);
            }
            else if (type == "pdf" && (targetFmt == "png" || targetFmt == "jpg"))
            {
                done->result = ConvertEngine::pdfToImages(
                    files.front(), AppPaths::gsPath(), targetFmt);
            }
            else if (type == "pdf" && targetFmt == "txt")
            {
                done->result = ConvertEngine::pdfToText(
                    files.front(), AppPaths::gsPath());
            }
            else
            {
                done->result = ConvertEngine::convertDocument(
                    files.front(),
                    targetFmt,
                    AppPaths::pandocPath(),
                    AppPaths::gsPath());
            }

            done->entry.outputPath = done->result.outputPath;
            Fl::awake(onJobFinished, done); })
            .detach();
        return;
    }

    // Guard document files from Compress / Merge / Target Size
    if (type == "document")
    {
        fl_alert("Office document files are only supported with the Convert action.");
        return;
    }

    if (action == 1)
    {
        if (files.size() < 2)
        {
            fl_alert("Select at least 2 files to merge.");
            return;
        }
        if (type == "image")
        {
            fl_alert("Merging is supported for PDF, Video, and Audio files.");
            return;
        }
    }

    if (action == 2)
    {
        if (type != "pdf" && type != "image")
        {
            fl_alert("Exact target size is currently supported for PDF and Image files.");
            return;
        }
        double val = 0.0;
        try
        {
            val = std::stod(app->targetSizeInput->value());
        }
        catch (...)
        {
            fl_alert("Enter a valid positive number for target size.");
            return;
        }
        if (val <= 0.0)
        {
            fl_alert("Enter a valid positive number for target size.");
            return;
        }
        int64_t multiplier = (app->targetUnitChoice->value() == 1)
                                 ? (1024LL * 1024LL)
                                 : 1024LL;
        int64_t targetBytes = static_cast<int64_t>(val * static_cast<double>(multiplier));

        std::string fileName = fs::path(files.front()).filename().string();
        startProgressUI(app, "Reducing " + type + " to target size...", fileName);

        std::thread([app, type, targetBytes, files = std::move(files)]()
                    {
            auto *done = new JobFinishedData{};
            done->app = app;
            done->entry.fileType = type;
            done->entry.operation = "target-size";
            done->entry.preset = std::to_string(targetBytes / 1024) + "KB";
            done->entry.createdAt = HistoryDB::currentTimestamp();
            done->entry.originalPath = files.front();
            done->entry.originalSize = totalFileSize({files.front()});

            if (type == "pdf") {
                done->label = "PDF Target Size Reduction";
                done->result = PdfEngine::reduceToTargetSize(files.front(), targetBytes);
            } else {
                done->label = "Image Target Size Reduction";
                done->result = ImageEngine::reduceToTargetSize(files.front(), targetBytes);
            }
            done->entry.outputPath = done->result.outputPath;
            Fl::awake(onJobFinished, done); })
            .detach();
        return;
    }

    std::string jobLabel = (action == 0)
                               ? ("Compressing " + type + "...")
                               : ("Merging " + std::to_string(files.size()) + " " + type + " files...");
    std::string fileSummary = (action == 0)
                                  ? fs::path(files.front()).filename().string()
                                  : (std::to_string(files.size()) + " files");
    startProgressUI(app, jobLabel, fileSummary);

    std::thread([app, action, preset, type, files = std::move(files)]()
                {
        auto *done = new JobFinishedData{};
        done->app = app;
        done->entry.fileType = type;
        done->entry.preset = presetName(preset);
        done->entry.createdAt = HistoryDB::currentTimestamp();

        if (action == 0) {
            done->entry.operation = "compress";
            done->entry.originalPath = files.front();
            done->entry.originalSize = totalFileSize({files.front()});

            if (type == "pdf") {
                done->label = "PDF Compression";
                done->result = PdfEngine::compress(files.front(), preset);
            } else if (type == "image") {
                done->label = "Image Compression";
                done->result = ImageEngine::compress(files.front(), preset);
            } else {
                done->label = (type == "audio") ? "Audio Compression" : "Video Compression";
                done->result = MediaEngine::compress(files.front(), preset);
            }
        } else {
            done->entry.operation = "merge";
            done->entry.originalPath = joinPaths(files);
            done->entry.originalSize = totalFileSize(files);

            if (type == "pdf") {
                done->label = "PDF Merge";
                done->result = PdfEngine::merge(files);
            } else {
                done->label = (type == "audio") ? "Audio Merge" : "Video Merge";
                done->result = MediaEngine::merge(files);
            }
        }
        done->entry.outputPath = done->result.outputPath;

        Fl::awake(onJobFinished, done); })
        .detach();
}

static void onFilterChanged(Fl_Widget *, void *userdata)
{
    refreshRecentTable(static_cast<AppState *>(userdata));
}

static void onOpenFile(Fl_Widget *, void *userdata)
{
    auto *app = static_cast<AppState *>(userdata);
    const HistoryEntry *e = app->recentTable->selectedEntry();
    if (!e)
    {
        fl_alert("Select a file from the table first.");
        return;
    }
    if (!fs::exists(e->outputPath))
    {
        fl_alert("File no longer exists on disk:\n%s", e->outputPath.c_str());
        return;
    }
    openFileInOS(e->outputPath);
}

static void onOpenFolder(Fl_Widget *, void *userdata)
{
    auto *app = static_cast<AppState *>(userdata);
    const HistoryEntry *e = app->recentTable->selectedEntry();
    if (!e)
    {
        fl_alert("Select a file from the table first.");
        return;
    }
    if (!fs::exists(e->outputPath))
    {
        fl_alert("File no longer exists on disk:\n%s", e->outputPath.c_str());
        return;
    }
    openFolderSelecting(e->outputPath);
}

static void onDeleteEntry(Fl_Widget *, void *userdata)
{
    auto *app = static_cast<AppState *>(userdata);
    const HistoryEntry *e = app->recentTable->selectedEntry();
    if (!e)
    {
        fl_alert("Select an entry to delete first.");
        return;
    }
    app->db.removeById(e->id);
    refreshRecentTable(app);
}

static void onCleanMissing(Fl_Widget *, void *userdata)
{
    auto *app = static_cast<AppState *>(userdata);
    int count = app->db.removeMissing();
    refreshRecentTable(app);
    fl_message("Removed %d missing %s from history.", count, count == 1 ? "entry" : "entries");
}

static void showUpdateResult(void *data)
{
    auto *res = static_cast<UpdateChecker::Result *>(data);
    if (!res->ok)
    {
        fl_alert("Update check failed:\n%s", res->error.c_str());
    }
    else if (res->updateAvailable)
    {
        int choice = fl_choice(
            "A new version of MediaSlim is available!\n\nCurrent: v%s\nLatest:  %s",
            "Later",
            "Open Download Page",
            nullptr,
            res->currentVersion.c_str(),
            res->latestVersion.c_str());
        if (choice == 1)
        {
            UpdateChecker::openUrl(res->releaseUrl);
        }
    }
    else
    {
        fl_message("You are up to date (v%s).", res->currentVersion.c_str());
    }
    delete res;
}

static void onCheckUpdates(Fl_Widget *, void *)
{
    std::thread([]()
                {
        auto *res = new UpdateChecker::Result(UpdateChecker::checkLatestRelease());
        Fl::awake(showUpdateResult, res); })
        .detach();
}

int main(int argc, char **argv)
{

#if defined(_WIN32) && defined(_DEBUG)
    _CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);
#endif

#ifdef _WIN32
    HANDLE singleInstanceMutex = CreateMutexW(nullptr, TRUE, L"Local\\MediaSlim_SingleInstance_Mutex");
    if (singleInstanceMutex && GetLastError() == ERROR_ALREADY_EXISTS)
    {
        HWND existing = FindWindowW(nullptr, L"MediaSlim - Compressor & Merger");
        if (existing)
        {
            if (IsIconic(existing))
            {
                ShowWindow(existing, SW_RESTORE);
            }
            else
            {
                ShowWindow(existing, SW_SHOW);
            }
            BringWindowToTop(existing);
            SetForegroundWindow(existing);
        }
        CloseHandle(singleInstanceMutex);
        return 0;
    }
#endif

    Fl::scheme("gtk+");
    Fl::lock();

    AppState app;

    auto *window = new Fl_Window(900, 600, "MediaSlim - Compressor & Merger");
    window->begin();

    auto *tabs = new Fl_Tabs(10, 10, 880, 580);
    tabs->begin();

    // Tab 1: Process
    auto *processTab = new Fl_Group(10, 35, 880, 555, "Process");
    processTab->begin();

    auto *dropHint = new Fl_Box(30, 48, 840, 22,
                                "Drag & drop PDF, Document, Image, Video, or Audio files below (or click Add Files...)");
    dropHint->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    dropHint->labelsize(12);

    app.fileList = new FileDropList(30, 72, 840, 195);
    app.fileList->onFilesDropped([&app](const std::vector<std::string> &dropped)
                                 { addFilePaths(&app, dropped); });

    auto *processRow = new Fl_Group(30, 285, 840, 36);
    processRow->begin();

    app.addFilesBtn = new Fl_Button(30, 285, 120, 36, "Add Files...");
    app.addFilesBtn->callback(onAddFiles, &app);

    auto *clearBtn = new Fl_Button(160, 285, 80, 36, "Clear");
    clearBtn->callback(onClearFiles, &app);

    auto *processSpacer = new Fl_Box(240, 285, 10, 36); // absorbs horizontal resize

    app.actionChoice = new Fl_Choice(305, 285, 140, 36, "Action:");
    app.actionChoice->add("Compress");
    app.actionChoice->add("Merge");
    app.actionChoice->add("Target Size");
    app.actionChoice->add("Convert");
    app.actionChoice->value(0);
    app.actionChoice->callback(onActionChanged, &app);

    app.presetChoice = new Fl_Choice(515, 285, 210, 36, "Preset:");
    app.presetChoice->add("Small (Max Savings)");
    app.presetChoice->add("Balanced (Daily Use)");
    app.presetChoice->add("High Quality");
    app.presetChoice->value(1);

    app.runBtn = new Fl_Button(750, 285, 120, 36, "Run");
    app.runBtn->labelfont(FL_BOLD);
    app.runBtn->callback(onRun, &app);

    processRow->resizable(processSpacer);
    processRow->end();

    // Row 2: Target Size + Convert Format (left)  |  spacer (right)
    auto *targetRow = new Fl_Group(30, 330, 840, 30);
    targetRow->begin();

    app.targetSizeInput = new Fl_Input(110, 330, 100, 30, "Target Size:");
    app.targetSizeInput->value("200");
    app.targetSizeInput->deactivate();

    app.targetUnitChoice = new Fl_Choice(220, 330, 70, 30);
    app.targetUnitChoice->add("KB");
    app.targetUnitChoice->add("MB");
    app.targetUnitChoice->value(0);
    app.targetUnitChoice->deactivate();

    app.convertFormatChoice = new Fl_Choice(410, 330, 110, 30, "Format:");
    app.convertFormatChoice->add("pdf");
    app.convertFormatChoice->add("docx");
    app.convertFormatChoice->add("txt");
    app.convertFormatChoice->add("odt");
    app.convertFormatChoice->add("rtf");
    app.convertFormatChoice->add("html");
    app.convertFormatChoice->add("png");
    app.convertFormatChoice->add("jpg");
    app.convertFormatChoice->add("webp");
    app.convertFormatChoice->add("bmp");
    app.convertFormatChoice->add("tiff");
    app.convertFormatChoice->value(0);
    app.convertFormatChoice->deactivate();

    auto *targetSpacer = new Fl_Box(530, 330, 340, 30); // absorbs horizontal resize

    targetRow->resizable(targetSpacer);
    targetRow->end();

    app.progress = new Fl_Progress(30, 378, 840, 28, "Idle");
    app.progress->minimum(0.0);
    app.progress->maximum(100.0);
    app.progress->value(0.0);
    app.progress->selection_color(fl_rgb_color(46, 134, 222));
    app.progress->labelcolor(FL_BLACK);

    app.statusBox = new Fl_Box(30, 412, 840, 24, "Ready. Add or drop files to begin.");
    app.statusBox->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    app.statusBox->labelsize(12);

    processTab->resizable(app.fileList);
    processTab->end();

    // Tab 2: Recent Files
    auto *recentTab = new Fl_Group(10, 35, 880, 555, "Recent Files");
    recentTab->begin();

    // Top filter row: Search / Type (left)  |  spacer (right)
    auto *filterRow = new Fl_Group(30, 55, 840, 32);
    filterRow->begin();

    app.searchInput = new Fl_Input(90, 55, 360, 32, "Search:");
    app.searchInput->when(FL_WHEN_CHANGED);
    app.searchInput->callback(onFilterChanged, &app);

    app.filterChoice = new Fl_Choice(520, 55, 160, 32, "Type:");
    app.filterChoice->add("All");
    app.filterChoice->add("PDF");
    app.filterChoice->add("Image");
    app.filterChoice->add("Video / Audio");
    app.filterChoice->value(0);
    app.filterChoice->callback(onFilterChanged, &app);

    auto *filterSpacer = new Fl_Box(685, 55, 185, 32); // absorbs horizontal resize

    filterRow->resizable(filterSpacer);
    filterRow->end();

    app.recentTable = new RecentFilesTable(30, 105, 840, 410);

    // Bottom button row: Open / Folder / Delete (left)  |  spacer  |  Clean Missing (right)
    auto *recentBtnRow = new Fl_Group(30, 530, 840, 34);
    recentBtnRow->begin();

    auto *openFileBtn = new Fl_Button(30, 530, 120, 34, "Open File");
    openFileBtn->callback(onOpenFile, &app);

    auto *openFolderBtn = new Fl_Button(160, 530, 130, 34, "Open Folder");
    openFolderBtn->callback(onOpenFolder, &app);

    auto *deleteBtn = new Fl_Button(300, 530, 120, 34, "Delete Entry");
    deleteBtn->callback(onDeleteEntry, &app);

    auto *recentSpacer = new Fl_Box(425, 530, 300, 34); // absorbs horizontal resize

    auto *cleanBtn = new Fl_Button(730, 530, 140, 34, "Clean Missing");
    cleanBtn->callback(onCleanMissing, &app);

    recentBtnRow->resizable(recentSpacer);
    recentBtnRow->end();

    recentTab->resizable(app.recentTable);
    recentTab->end();
    tabs->end();

    auto *headerBar = new Fl_Group(10, 10, 880, 25);
    headerBar->begin();
    auto *headerSpacer = new Fl_Box(10, 10, 740, 25); // absorbs horizontal resize
    auto *btnUpdates = new Fl_Button(755, 11, 130, 22, "Check for Updates");
    btnUpdates->labelsize(11);
    btnUpdates->callback(onCheckUpdates);
    headerBar->resizable(headerSpacer);
    headerBar->end();

    window->resizable(tabs);
    window->end();
    window->size_range(900, 600);

#ifdef _WIN32
    HICON hIcon = static_cast<HICON>(LoadImageW(
        GetModuleHandleW(nullptr),
        MAKEINTRESOURCEW(101),
        IMAGE_ICON,
        0, 0,
        LR_DEFAULTSIZE | LR_SHARED));
    if (hIcon)
    {
        window->icon(hIcon);
    }
#endif

    refreshRecentTable(&app);

    window->show(argc, argv);
    int rc = Fl::run();
    delete window;
#ifdef _WIN32
    if (singleInstanceMutex)
    {
        ReleaseMutex(singleInstanceMutex);
        CloseHandle(singleInstanceMutex);
    }
#endif
    return rc;
}