#include "ui/FileDropList.hpp"
#include <FL/Fl.H>
#include <filesystem>
#include <sstream>

namespace fs = std::filesystem;

FileDropList::FileDropList(int x, int y, int w, int h, const char *label)
    : Fl_Hold_Browser(x, y, w, h, label)
{
    textsize(13);
}

std::vector<std::string> FileDropList::parseDroppedPaths(const char *raw)
{
    std::vector<std::string> paths;
    if (!raw)
        return paths;

    std::istringstream iss(raw);
    std::string line;
    while (std::getline(iss, line))
    {
        // Strip trailing CR/spaces
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' '))
        {
            line.pop_back();
        }
        // Strip file:// prefix if present (common on some drop sources)
        if (line.rfind("file:///", 0) == 0)
        {
            line = line.substr(8);
        }
        else if (line.rfind("file://", 0) == 0)
        {
            line = line.substr(7);
        }

        if (!line.empty() && fs::exists(line) && fs::is_regular_file(line))
        {
            paths.push_back(line);
        }
    }
    return paths;
}

int FileDropList::handle(int event)
{
    switch (event)
    {
    case FL_DND_ENTER:
    case FL_DND_DRAG:
    case FL_DND_RELEASE:
        return 1;

    case FL_PASTE:
    {
        auto files = parseDroppedPaths(Fl::event_text());
        if (!files.empty() && callback_)
        {
            callback_(files);
        }
        return 1;
    }

    default:
        return Fl_Hold_Browser::handle(event);
    }
}