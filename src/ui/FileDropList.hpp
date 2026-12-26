#pragma once
#include <FL/Fl_Hold_Browser.H>
#include <functional>
#include <string>
#include <vector>

class FileDropList : public Fl_Hold_Browser
{
public:
    using FilesDroppedCallback = std::function<void(const std::vector<std::string> &)>;

    FileDropList(int x, int y, int w, int h, const char *label = nullptr);

    void onFilesDropped(FilesDroppedCallback cb) { callback_ = std::move(cb); }
    int handle(int event) override;

private:
    static std::vector<std::string> parseDroppedPaths(const char *raw);
    FilesDroppedCallback callback_;
};