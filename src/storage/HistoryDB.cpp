#include "storage/HistoryDB.hpp"
#include "sqlite3.h"

#include <chrono>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <sstream>

namespace fs = std::filesystem;

HistoryDB::HistoryDB(const std::string &dbPath)
{
    if (sqlite3_open(dbPath.c_str(), &db_) != SQLITE_OK)
    {
        if (db_)
        {
            sqlite3_close(db_);
            db_ = nullptr;
        }
        return;
    }
    initSchema();
}

HistoryDB::~HistoryDB()
{
    if (db_)
    {
        sqlite3_close(db_);
        db_ = nullptr;
    }
}

bool HistoryDB::initSchema()
{
    const char *sql = R"(
        CREATE TABLE IF NOT EXISTS history (
            id            INTEGER PRIMARY KEY AUTOINCREMENT,
            original_path TEXT    NOT NULL,
            output_path   TEXT    NOT NULL,
            file_type     TEXT    NOT NULL,
            operation     TEXT    NOT NULL,
            preset        TEXT    NOT NULL,
            original_size INTEGER NOT NULL,
            final_size    INTEGER NOT NULL,
            created_at    TEXT    NOT NULL
        );
        CREATE INDEX IF NOT EXISTS idx_history_created ON history(created_at DESC);
        CREATE INDEX IF NOT EXISTS idx_history_type    ON history(file_type);
    )";
    char *err = nullptr;
    int rc = sqlite3_exec(db_, sql, nullptr, nullptr, &err);
    if (err)
        sqlite3_free(err);
    return rc == SQLITE_OK;
}

bool HistoryDB::insert(const HistoryEntry &entry)
{
    if (!db_)
        return false;
    const char *sql = R"(
        INSERT INTO history
            (original_path, output_path, file_type, operation, preset, original_size, final_size, created_at)
        VALUES (?, ?, ?, ?, ?, ?, ?, ?);
    )";

    sqlite3_stmt *stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK)
        return false;

    std::string ts = entry.createdAt.empty() ? currentTimestamp() : entry.createdAt;
    sqlite3_bind_text(stmt, 1, entry.originalPath.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, entry.outputPath.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, entry.fileType.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, entry.operation.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, entry.preset.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 6, entry.originalSize);
    sqlite3_bind_int64(stmt, 7, entry.finalSize);
    sqlite3_bind_text(stmt, 8, ts.c_str(), -1, SQLITE_TRANSIENT);

    bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return ok;
}

std::vector<HistoryEntry> HistoryDB::query(const std::string &search,
                                           const std::string &typeFilter) const
{
    std::vector<HistoryEntry> rows;
    if (!db_)
        return rows;

    std::string sql =
        "SELECT id, original_path, output_path, file_type, operation, preset, "
        "original_size, final_size, created_at FROM history WHERE 1=1";

    bool hasSearch = !search.empty();
    bool hasType = (!typeFilter.empty() && typeFilter != "All");

    if (hasSearch)
        sql += " AND (output_path LIKE ? OR original_path LIKE ?)";
    if (hasType)
    {
        if (typeFilter == "Video / Audio")
        {
            sql += " AND (file_type = 'video' OR file_type = 'audio')";
        }
        else
        {
            sql += " AND file_type = ?";
        }
    }
    sql += " ORDER BY id DESC LIMIT 500;";

    sqlite3_stmt *stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK)
        return rows;

    int idx = 1;
    std::string pattern = "%" + search + "%";
    if (hasSearch)
    {
        sqlite3_bind_text(stmt, idx++, pattern.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, idx++, pattern.c_str(), -1, SQLITE_TRANSIENT);
    }
    if (hasType && typeFilter != "Video / Audio")
    {
        std::string lower = (typeFilter == "PDF") ? "pdf" : "image";
        sqlite3_bind_text(stmt, idx++, lower.c_str(), -1, SQLITE_TRANSIENT);
    }

    auto readText = [](sqlite3_stmt *s, int col) -> std::string
    {
        const unsigned char *txt = sqlite3_column_text(s, col);
        return txt ? reinterpret_cast<const char *>(txt) : "";
    };

    while (sqlite3_step(stmt) == SQLITE_ROW)
    {
        HistoryEntry e;
        e.id = sqlite3_column_int64(stmt, 0);
        e.originalPath = readText(stmt, 1);
        e.outputPath = readText(stmt, 2);
        e.fileType = readText(stmt, 3);
        e.operation = readText(stmt, 4);
        e.preset = readText(stmt, 5);
        e.originalSize = sqlite3_column_int64(stmt, 6);
        e.finalSize = sqlite3_column_int64(stmt, 7);
        e.createdAt = readText(stmt, 8);
        rows.push_back(std::move(e));
    }

    sqlite3_finalize(stmt);
    return rows;
}

bool HistoryDB::removeById(int64_t id)
{
    if (!db_)
        return false;
    sqlite3_stmt *stmt = nullptr;
    if (sqlite3_prepare_v2(db_, "DELETE FROM history WHERE id = ?;", -1, &stmt, nullptr) != SQLITE_OK)
    {
        return false;
    }
    sqlite3_bind_int64(stmt, 1, id);
    bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return ok;
}

int HistoryDB::removeMissing()
{
    auto all = query();
    int removed = 0;
    for (const auto &e : all)
    {
        if (!fs::exists(e.outputPath))
        {
            if (removeById(e.id))
                ++removed;
        }
    }
    return removed;
}

std::string HistoryDB::formatBytes(int64_t bytes)
{
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(1);
    double b = static_cast<double>(bytes);
    if (b < 1024.0)
        return std::to_string(bytes) + " B";
    if (b < 1024.0 * 1024.0)
    {
        oss << (b / 1024.0) << " KB";
        return oss.str();
    }
    if (b < 1024.0 * 1024.0 * 1024.0)
    {
        oss << (b / (1024.0 * 1024.0)) << " MB";
        return oss.str();
    }
    oss << (b / (1024.0 * 1024.0 * 1024.0)) << " GB";
    return oss.str();
}

std::string HistoryDB::formatSavings(int64_t originalBytes, int64_t finalBytes)
{
    std::string base = formatBytes(originalBytes) + " -> " + formatBytes(finalBytes);
    if (originalBytes <= 0)
        return base;
    double pct = (static_cast<double>(originalBytes - finalBytes) /
                  static_cast<double>(originalBytes)) *
                 100.0;
    std::ostringstream oss;
    oss << base << " (" << std::fixed << std::setprecision(0)
        << (pct >= 0.0 ? "-" : "+") << std::abs(pct) << "%)";
    return oss.str();
}

std::string HistoryDB::currentTimestamp()
{
    auto now = std::chrono::system_clock::now();
    std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &tt);
#else
    localtime_r(&tt, &tm);
#endif
    std::ostringstream oss;
    oss << std::put_time(&tm, "%Y-%m-%d %H:%M:%S");
    return oss.str();
}