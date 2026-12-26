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
#include "storage/HistoryDB.hpp"
#include "ui/RecentFilesTable.hpp"
#include "ui/FileDropList.hpp"
#include "core/AppPaths.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

#include "core/UpdateChecker.hpp"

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
    Fl_Progress *progress = nullptr;

    Fl_Input *searchInput = nullptr;
    Fl_Choice *filterChoice = nullptr;
    RecentFilesTable *recentTable = nullptr;

    Fl_Input *targetSizeInput = nullptr;
    Fl_Choice *targetUnitChoice = nullptr;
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

static void onJobFinished(void *data)
{
    auto *info = static_cast<JobFinishedData *>(data);
    AppState *app = info->app;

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
        app->progress->copy_label("Done!");

        std::string saved = HistoryDB::formatSavings(info->entry.originalSize, info->entry.finalSize);
        std::string msg = info->label + " complete!\n" + saved;
        if (!info->result.output.empty())
        {
            msg += "\n" + info->result.output;
        }
        msg += "\nSaved to:\n" + info->result.outputPath;
        fl_message("%s", msg.c_str());
    }
    else
    {
        app->progress->value(0.0);
        app->progress->copy_label("Failed");
        std::string msg = info->label + " failed:\n" + info->result.output;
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
    chooser.title("Select PDF, Image, Video, or Audio Files");
    chooser.type(Fl_Native_File_Chooser::BROWSE_MULTI_FILE);
    chooser.filter(
        "Supported Files\t*.{pdf,jpg,jpeg,png,webp,bmp,tif,tiff,mp4,mkv,mov,avi,webm,wmv,m4v,mp3,wav,m4a,flac,aac,ogg,opus}\n"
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
    bool isTarget = (app->actionChoice->value() == 2);
    if (isTarget)
    {
        app->presetChoice->deactivate();
        app->targetSizeInput->activate();
        app->targetUnitChoice->activate();
    }
    else
    {
        app->presetChoice->activate();
        app->targetSizeInput->deactivate();
        app->targetUnitChoice->deactivate();
    }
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

    int action = app->actionChoice->value(); // 0 = Compress, 1 = Merge
    Preset preset = selectedPreset(app->presetChoice);
    std::vector<std::string> files = app->selectedFiles;
    std::string type = detectFileType(files.front());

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

        app->isBusy = true;
        app->runBtn->deactivate();
        app->addFilesBtn->deactivate();
        app->progress->value(50.0);
        app->progress->copy_label(("Reducing " + type + " to target size...").c_str());

        std::thread([app, type, targetBytes, files = std::move(files)]()
                    {
        auto* done = new JobFinishedData{};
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

    app->isBusy = true;
    app->runBtn->deactivate();
    app->addFilesBtn->deactivate();
    app->progress->value(50.0);
    app->progress->copy_label(action == 0 ? ("Compressing " + type + "...").c_str()
                                          : ("Merging " + type + "...").c_str());

    std::thread([app, action, preset, type, files = std::move(files)]()
                {
        auto* done = new JobFinishedData{};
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
        auto* res = new UpdateChecker::Result(UpdateChecker::checkLatestRelease());
        Fl::awake(showUpdateResult, res); })
        .detach();
}

int main(int argc, char **argv)
{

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
                                "Drag & drop PDF, Image, Video, or Audio files into the box below (or click Add Files...)");
    dropHint->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    dropHint->labelsize(12);

    app.fileList = new FileDropList(30, 72, 840, 195);
    app.fileList->onFilesDropped([&app](const std::vector<std::string> &dropped)
                                 { addFilePaths(&app, dropped); });

    app.addFilesBtn = new Fl_Button(30, 285, 120, 36, "Add Files...");
    app.addFilesBtn->callback(onAddFiles, &app);

    auto *clearBtn = new Fl_Button(160, 285, 80, 36, "Clear");
    clearBtn->callback(onClearFiles, &app);

    app.actionChoice = new Fl_Choice(305, 285, 140, 36, "Action:");
    app.actionChoice->add("Compress");
    app.actionChoice->add("Merge");
    app.actionChoice->value(0);

    app.presetChoice = new Fl_Choice(515, 285, 210, 36, "Preset:");
    app.presetChoice->add("Small (Max Savings)");
    app.presetChoice->add("Balanced (Daily Use)");
    app.presetChoice->add("High Quality");
    app.presetChoice->value(1);

    app.actionChoice->add("Target Size");
    app.actionChoice->callback(onActionChanged, &app);

    app.targetSizeInput = new Fl_Input(110, 330, 100, 30, "Target Size:");
    app.targetSizeInput->value("200");
    app.targetSizeInput->deactivate();

    app.targetUnitChoice = new Fl_Choice(220, 330, 70, 30);
    app.targetUnitChoice->add("KB");
    app.targetUnitChoice->add("MB");
    app.targetUnitChoice->value(0);
    app.targetUnitChoice->deactivate();

    app.runBtn = new Fl_Button(750, 285, 120, 36, "Run");
    app.runBtn->labelfont(FL_BOLD);
    app.runBtn->callback(onRun, &app);

    app.progress = new Fl_Progress(30, 378, 840, 28, "Idle");
    app.progress->minimum(0.0);
    app.progress->maximum(100.0);
    app.progress->value(0.0);

    processTab->end();

    // Tab 2: Recent Files
    auto *recentTab = new Fl_Group(10, 35, 880, 555, "Recent Files");
    recentTab->begin();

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

    app.recentTable = new RecentFilesTable(30, 105, 840, 410);

    auto *openFileBtn = new Fl_Button(30, 530, 120, 34, "Open File");
    openFileBtn->callback(onOpenFile, &app);

    auto *openFolderBtn = new Fl_Button(160, 530, 130, 34, "Open Folder");
    openFolderBtn->callback(onOpenFolder, &app);

    auto *deleteBtn = new Fl_Button(300, 530, 120, 34, "Delete Entry");
    deleteBtn->callback(onDeleteEntry, &app);

    auto *cleanBtn = new Fl_Button(730, 530, 140, 34, "Clean Missing");
    cleanBtn->callback(onCleanMissing, &app);

    recentTab->end();
    tabs->end();

    auto *btnUpdates = new Fl_Button(755, 11, 130, 22, "Check for Updates");
    btnUpdates->labelsize(11);
    btnUpdates->callback(onCheckUpdates);

    window->resizable(tabs);
    window->end();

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
#ifdef _WIN32
    if (singleInstanceMutex)
    {
        ReleaseMutex(singleInstanceMutex);
        CloseHandle(singleInstanceMutex);
    }
#endif
    return rc;
}