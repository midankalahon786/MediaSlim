#pragma once
#include <FL/Fl_Table_Row.H>
#include "storage/HistoryDB.hpp"
#include <vector>

class RecentFilesTable : public Fl_Table_Row
{
public:
    RecentFilesTable(int x, int y, int w, int h, const char *label = nullptr);

    void setEntries(std::vector<HistoryEntry> entries);
    const HistoryEntry *selectedEntry();

protected:
    void draw_cell(TableContext context, int r, int c,
                   int x, int y, int w, int h) override;

private:
    std::vector<HistoryEntry> entries_;
};