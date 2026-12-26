#include "ui/RecentFilesTable.hpp"
#include <FL/fl_draw.H>
#include <filesystem>

namespace fs = std::filesystem;

RecentFilesTable::RecentFilesTable(int x, int y, int w, int h, const char *label)
    : Fl_Table_Row(x, y, w, h, label)
{
    type(SELECT_SINGLE);
    col_header(1);
    col_header_height(28);
    col_resize(1);
    row_header(0);
    row_height_all(26);
    cols(5);

    col_width(0, 260); // File Name
    col_width(1, 70);  // Type
    col_width(2, 90);  // Action
    col_width(3, 240); // Size Saved
    col_width(4, 155); // Date
    end();
}

void RecentFilesTable::setEntries(std::vector<HistoryEntry> entries)
{
    entries_ = std::move(entries);
    select_all_rows(0);
    rows(static_cast<int>(entries_.size()));
    redraw();
}

const HistoryEntry *RecentFilesTable::selectedEntry()
    {
        for (int r = 0; r < static_cast<int>(entries_.size()); ++r)
        {
            if (row_selected(r))
            {
                return &entries_[static_cast<size_t>(r)];
            }
        }
        return nullptr;
    }

    void RecentFilesTable::draw_cell(TableContext context, int r, int c,
                                     int x, int y, int w, int h)
    {
        static const char *headers[5] = {
            "File Name", "Type", "Action", "Size Saved", "Date"};

        switch (context)
        {
        case CONTEXT_STARTPAGE:
            fl_font(FL_HELVETICA, 13);
            return;

        case CONTEXT_COL_HEADER:
            fl_push_clip(x, y, w, h);
            fl_draw_box(FL_THIN_UP_BOX, x, y, w, h, col_header_color());
            fl_color(FL_BLACK);
            fl_font(FL_HELVETICA_BOLD, 13);
            fl_draw(headers[c], x + 6, y, w - 12, h, FL_ALIGN_LEFT);
            fl_pop_clip();
            return;

        case CONTEXT_CELL:
        {
            if (r < 0 || r >= static_cast<int>(entries_.size()))
                return;
            const auto &e = entries_[static_cast<size_t>(r)];

            std::string text;
            switch (c)
            {
            case 0:
                text = fs::path(e.outputPath).filename().string();
                break;
            case 1:
                text = e.fileType;
                break;
            case 2:
                text = e.operation;
                break;
            case 3:
                text = HistoryDB::formatSavings(e.originalSize, e.finalSize);
                break;
            case 4:
                text = e.createdAt;
                break;
            default:
                break;
            }

            fl_push_clip(x, y, w, h);
            Fl_Color bg = row_selected(r) ? fl_rgb_color(196, 222, 255) : FL_WHITE;
            fl_color(bg);
            fl_rectf(x, y, w, h);

            fl_color(FL_LIGHT2);
            fl_rect(x, y, w, h);

            fl_color(FL_BLACK);
            fl_font(FL_HELVETICA, 13);
            fl_draw(text.c_str(), x + 6, y, w - 12, h, FL_ALIGN_LEFT);
            fl_pop_clip();
            return;
        }

        default:
            return;
        }
    }