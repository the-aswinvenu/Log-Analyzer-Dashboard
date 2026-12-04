#include "database/sqlite_connection.hpp"
#include "core/service_error.hpp"

#include <utility>

namespace log_analyzer::database {

namespace {

[[nodiscard]] std::string path_to_utf8(const std::filesystem::path& p) {
    return p.u8string();
}

} // namespace

SqliteConnection::SqliteConnection(const std::filesystem::path& db_path, int flags) {
    if ((flags & SQLITE_OPEN_CREATE) != 0 && db_path.has_parent_path()) {
        std::filesystem::create_directories(db_path.parent_path());
    }

    sqlite3* raw = nullptr;
    const int rc = sqlite3_open_v2(path_to_utf8(db_path).c_str(), &raw, flags, nullptr);
    if (rc != SQLITE_OK) {
        const std::string err = raw != nullptr ? sqlite3_errmsg(raw) : sqlite3_errstr(rc);
        if (raw != nullptr) {
            sqlite3_close_v2(raw);
        }
        throw core::ServiceError(core::ErrorCode::StorageError,
                                 "Failed to open SQLite database: " + err);
    }
    db_ = raw;
}

SqliteConnection::~SqliteConnection() {
    close();
}

SqliteConnection::SqliteConnection(SqliteConnection&& other) noexcept
    : db_(std::exchange(other.db_, nullptr)) {}

SqliteConnection& SqliteConnection::operator=(SqliteConnection&& other) noexcept {
    if (this != &other) {
        close();
        db_ = std::exchange(other.db_, nullptr);
    }
    return *this;
}

void SqliteConnection::close() noexcept {
    if (db_ != nullptr) {
        sqlite3_close_v2(db_);
        db_ = nullptr;
    }
}

void SqliteConnection::execute(const char* sql) const {
    if (db_ == nullptr) {
        throw core::ServiceError(core::ErrorCode::StorageError, "SQLite connection is closed");
    }
    char* errmsg = nullptr;
    const int rc = sqlite3_exec(db_, sql, nullptr, nullptr, &errmsg);
    if (rc != SQLITE_OK) {
        const std::string msg = errmsg != nullptr ? errmsg : sqlite3_errmsg(db_);
        sqlite3_free(errmsg);
        throw core::ServiceError(core::ErrorCode::StorageError,
                                 "SQLite execution error: " + msg);
    }
}

SqliteStatement::SqliteStatement(sqlite3* db, std::string_view sql) : db_(db) {
    if (db_ == nullptr) {
        throw core::ServiceError(core::ErrorCode::StorageError,
                                 "Cannot prepare statement on closed SQLite connection");
    }
    const int rc = sqlite3_prepare_v2(db_, sql.data(), static_cast<int>(sql.size()), &stmt_, nullptr);
    if (rc != SQLITE_OK) {
        throw core::ServiceError(core::ErrorCode::StorageError,
                                 std::string("SQLite prepare error: ") + sqlite3_errmsg(db_));
    }
}

SqliteStatement::~SqliteStatement() {
    if (stmt_ != nullptr) {
        sqlite3_finalize(stmt_);
        stmt_ = nullptr;
    }
}

void SqliteStatement::reset() {
    sqlite3_reset(stmt_);
    sqlite3_clear_bindings(stmt_);
}

void SqliteStatement::bind_null(int index) {
    if (sqlite3_bind_null(stmt_, index) != SQLITE_OK) {
        throw core::ServiceError(core::ErrorCode::StorageError,
                                 std::string("SQLite bind_null error: ") + sqlite3_errmsg(db_));
    }
}

void SqliteStatement::bind_int(int index, int value) {
    if (sqlite3_bind_int(stmt_, index, value) != SQLITE_OK) {
        throw core::ServiceError(core::ErrorCode::StorageError,
                                 std::string("SQLite bind_int error: ") + sqlite3_errmsg(db_));
    }
}

void SqliteStatement::bind_int64(int index, std::int64_t value) {
    if (sqlite3_bind_int64(stmt_, index, value) != SQLITE_OK) {
        throw core::ServiceError(core::ErrorCode::StorageError,
                                 std::string("SQLite bind_int64 error: ") + sqlite3_errmsg(db_));
    }
}

void SqliteStatement::bind_text(int index, std::string_view value) {
    // Pass `SQLITE_TRANSIENT` so SQLite copies the string safely regardless of caller buffer lifetime.
    const char* ptr = value.empty() ? "" : value.data();
    if (sqlite3_bind_text(stmt_, index, ptr, static_cast<int>(value.size()), SQLITE_TRANSIENT) !=
        SQLITE_OK) {
        throw core::ServiceError(core::ErrorCode::StorageError,
                                 std::string("SQLite bind_text error: ") + sqlite3_errmsg(db_));
    }
}

void SqliteStatement::bind_optional_text(int index, const std::optional<std::string>& value) {
    if (value.has_value()) {
        bind_text(index, *value);
    } else {
        bind_null(index);
    }
}

void SqliteStatement::bind_optional_int64(int index, const std::optional<std::int64_t>& value) {
    if (value.has_value()) {
        bind_int64(index, *value);
    } else {
        bind_null(index);
    }
}

SqliteStatement::StepResult SqliteStatement::step() {
    const int rc = sqlite3_step(stmt_);
    if (rc == SQLITE_ROW) {
        return StepResult::Row;
    }
    if (rc == SQLITE_DONE) {
        return StepResult::Done;
    }
    throw core::ServiceError(core::ErrorCode::StorageError,
                             std::string("SQLite step error: ") + sqlite3_errmsg(db_));
}

bool SqliteStatement::is_null(int col) const {
    return sqlite3_column_type(stmt_, col) == SQLITE_NULL;
}

int SqliteStatement::column_int(int col) const {
    return sqlite3_column_int(stmt_, col);
}

std::int64_t SqliteStatement::column_int64(int col) const {
    return sqlite3_column_int64(stmt_, col);
}

std::string SqliteStatement::column_text(int col) const {
    const unsigned char* txt = sqlite3_column_text(stmt_, col);
    if (txt == nullptr) {
        return {};
    }
    const int len = sqlite3_column_bytes(stmt_, col);
    return std::string(reinterpret_cast<const char*>(txt), static_cast<std::size_t>(len));
}

std::optional<std::string> SqliteStatement::column_optional_text(int col) const {
    if (is_null(col)) {
        return std::nullopt;
    }
    return column_text(col);
}

std::optional<std::int64_t> SqliteStatement::column_optional_int64(int col) const {
    if (is_null(col)) {
        return std::nullopt;
    }
    return column_int64(col);
}

SqliteTransaction::SqliteTransaction(const SqliteConnection& conn, bool immediate) : conn_(conn) {
    conn_.execute(immediate ? "BEGIN IMMEDIATE;" : "BEGIN;");
}

SqliteTransaction::~SqliteTransaction() {
    if (!committed_) {
        try {
            conn_.execute("ROLLBACK;");
        } catch (...) {
        }
    }
}

void SqliteTransaction::commit() {
    if (!committed_) {
        conn_.execute("COMMIT;");
        committed_ = true;
    }
}

SqliteDatabase::SqliteDatabase(std::filesystem::path db_path)
    : db_path_(std::move(db_path)),
      writer_(db_path_, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX) {
    writer_.execute("PRAGMA foreign_keys = ON;");
    writer_.execute("PRAGMA journal_mode = WAL;");
    writer_.execute("PRAGMA synchronous = NORMAL;");
    writer_.execute("PRAGMA busy_timeout = 5000;");
}

SqliteConnection SqliteDatabase::open_reader() const {
    SqliteConnection reader(db_path_, SQLITE_OPEN_READONLY | SQLITE_OPEN_FULLMUTEX);
    reader.execute("PRAGMA foreign_keys = ON;");
    reader.execute("PRAGMA busy_timeout = 5000;");
    return reader;
}

} // namespace log_analyzer::database
