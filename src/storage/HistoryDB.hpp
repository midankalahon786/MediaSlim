#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct HistoryEntry
{
    int64_t id = 0;
    std::string originalPath;
    std::string outputPath;
    std::string fileType;  // "pdf", "image", "video", "audio"
    std::string operation; // "compress", "merge"
    std::string preset;    // "small", "balanced", "high"
    int64_t originalSize = 0;
    int64_t finalSize = 0;
    std::string createdAt; // "YYYY-MM-DD HH:MM:SS"
};

struct sqlite3;

class HistoryDB
{
public:
    explicit HistoryDB(const std::string &dbPath = "history.db");
    ~HistoryDB();

    HistoryDB(const HistoryDB &) = delete;
    HistoryDB &operator=(const HistoryDB &) = delete;

    bool isOpen() const { return db_ != nullptr; }
    bool insert(const HistoryEntry &entry);
    std::vector<HistoryEntry> query(const std::string &search = "",
                                    const std::string &typeFilter = "All") const;
    bool removeById(int64_t id);
    int removeMissing();

    static std::string formatBytes(int64_t bytes);
    static std::string formatSavings(int64_t originalBytes, int64_t finalBytes);
    static std::string currentTimestamp();

private:
    bool initSchema();
    sqlite3 *db_ = nullptr;
};