#pragma once

#include <sqlite3.h>

#include <cstdint>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace log_analyzer::database {

/**
 * @brief RAII wrapper owning a `sqlite3*` handle (`sqlite3_open_v2` / `sqlite3_close_v2`).
 *
 * Strictly uses the SQLite C API directly—no ORM or third-party DB library—so the
 * storage layer remains completely unaffected during Stage 3's networking migration.
 */
class SqliteConnection {
public:
    SqliteConnection() = default;
    SqliteConnection(const std::filesystem::path& db_path, int flags);
    ~SqliteConnection();

    SqliteConnection(const SqliteConnection&) = delete;
    SqliteConnection& operator=(const SqliteConnection&) = delete;
    SqliteConnection(SqliteConnection&& other) noexcept;
    SqliteConnection& operator=(SqliteConnection&& other) noexcept;

    void execute(const char* sql) const;
    [[nodiscard]] sqlite3* handle() const noexcept { return db_; }
    [[nodiscard]] bool is_open() const noexcept { return db_ != nullptr; }

private:
    void close() noexcept;

    sqlite3* db_{nullptr};
};

/**
 * @brief RAII wrapper owning a prepared `sqlite3_stmt*` with typed bindings/column accessors.
 *
 * All user-supplied parameters MUST go through `bind_*` placeholders (`?`), preventing
 * SQL injection by construction.
 */
class SqliteStatement {
public:
    enum class StepResult {
        Row,
        Done,
    };

    SqliteStatement(sqlite3* db, std::string_view sql);
    ~SqliteStatement();

    SqliteStatement(const SqliteStatement&) = delete;
    SqliteStatement& operator=(const SqliteStatement&) = delete;

    void reset();
    void bind_null(int index);
    void bind_int(int index, int value);
    void bind_int64(int index, std::int64_t value);
    void bind_text(int index, std::string_view value);
    void bind_optional_text(int index, const std::optional<std::string>& value);
    void bind_optional_int64(int index, const std::optional<std::int64_t>& value);

    [[nodiscard]] StepResult step();

    [[nodiscard]] bool is_null(int col) const;
    [[nodiscard]] int column_int(int col) const;
    [[nodiscard]] std::int64_t column_int64(int col) const;
    [[nodiscard]] std::string column_text(int col) const;
    [[nodiscard]] std::optional<std::string> column_optional_text(int col) const;
    [[nodiscard]] std::optional<std::int64_t> column_optional_int64(int col) const;

private:
    sqlite3* db_{nullptr};
    sqlite3_stmt* stmt_{nullptr};
};

/**
 * @brief RAII transaction guard that automatically executes `ROLLBACK` on destruction
 *        if `commit()` was not called (exception-safe batched inserts).
 */
class SqliteTransaction {
public:
    explicit SqliteTransaction(const SqliteConnection& conn, bool immediate = true);
    ~SqliteTransaction();

    SqliteTransaction(const SqliteTransaction&) = delete;
    SqliteTransaction& operator=(const SqliteTransaction&) = delete;

    void commit();

private:
    const SqliteConnection& conn_;
    bool committed_{false};
};

/**
 * @brief Coordinates WAL-mode SQLite access: a mutex-serialized writer connection plus
 *        independent read-only snapshot connections for concurrent dashboard queries.
 */
class SqliteDatabase {
public:
    explicit SqliteDatabase(std::filesystem::path db_path);

    [[nodiscard]] const std::filesystem::path& path() const noexcept { return db_path_; }

    template <typename Fn>
    decltype(auto) with_writer(Fn&& fn) {
        std::lock_guard<std::mutex> lock(write_mutex_);
        return fn(writer_);
    }

    [[nodiscard]] SqliteConnection open_reader() const;

private:
    std::filesystem::path db_path_;
    std::mutex write_mutex_;
    SqliteConnection writer_;
};

} // namespace log_analyzer::database
