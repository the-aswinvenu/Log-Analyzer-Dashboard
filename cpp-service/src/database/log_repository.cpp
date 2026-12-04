#include "database/log_repository.hpp"
#include "core/service_error.hpp"

#include <algorithm>
#include <utility>

namespace log_analyzer::database {

namespace {

[[nodiscard]] std::string escape_like_pattern(std::string_view input) {
    std::string out;
    out.reserve(input.size() + 4);
    for (char ch : input) {
        if (ch == '\\' || ch == '%' || ch == '_') {
            out.push_back('\\');
        }
        out.push_back(ch);
    }
    return out;
}

struct BuiltWhereClause {
    std::string sql{"WHERE 1=1"};
    std::vector<std::string> params;
};

[[nodiscard]] BuiltWhereClause build_where_clause(const LogQueryFilter& filter,
                                                  std::optional<std::int64_t> after_id = std::nullopt) {
    BuiltWhereClause clause;

    if (after_id.has_value()) {
        clause.sql += " AND id > " + std::to_string(*after_id);
    }
    if (filter.job_id.has_value() && !filter.job_id->empty()) {
        clause.sql += " AND job_id = ?";
        clause.params.push_back(*filter.job_id);
    }
    if (filter.severity.has_value()) {
        clause.sql += " AND severity = ?";
        clause.params.emplace_back(core::to_string(*filter.severity));
    }
    if (filter.event_type.has_value()) {
        clause.sql += " AND event_type = ?";
        clause.params.emplace_back(core::to_string(*filter.event_type));
    }
    if (filter.process_name.has_value() && !filter.process_name->empty()) {
        clause.sql += " AND process_name = ?";
        clause.params.push_back(*filter.process_name);
    }
    if (filter.hostname.has_value() && !filter.hostname->empty()) {
        clause.sql += " AND hostname = ?";
        clause.params.push_back(*filter.hostname);
    }
    if (filter.source_ip.has_value() && !filter.source_ip->empty()) {
        clause.sql += " AND source_ip = ?";
        clause.params.push_back(*filter.source_ip);
    }
    if (filter.username.has_value() && !filter.username->empty()) {
        clause.sql += " AND username = ?";
        clause.params.push_back(*filter.username);
    }
    if (filter.from.has_value() && !filter.from->empty()) {
        clause.sql += " AND timestamp_sort >= ?";
        clause.params.push_back(*filter.from);
    }
    if (filter.to.has_value() && !filter.to->empty()) {
        clause.sql += " AND timestamp_sort <= ?";
        clause.params.push_back(*filter.to);
    }
    if (!filter.include_malformed) {
        clause.sql += " AND is_malformed = 0";
    }
    if (filter.search.has_value() && !filter.search->empty()) {
        const std::string pattern = "%" + escape_like_pattern(*filter.search) + "%";
        clause.sql +=
            " AND (message LIKE ? ESCAPE '\\' OR raw_line LIKE ? ESCAPE '\\' OR "
            "process_name LIKE ? ESCAPE '\\' OR COALESCE(username, '') LIKE ? ESCAPE '\\' OR "
            "COALESCE(source_ip, '') LIKE ? ESCAPE '\\')";
        for (int i = 0; i < 5; ++i) {
            clause.params.push_back(pattern);
        }
    }

    return clause;
}

[[nodiscard]] const char* map_sort_column(std::string_view sort_by) {
    if (sort_by.empty() || sort_by == "id") {
        return "id";
    }
    if (sort_by == "line_number" || sort_by == "lineNumber") {
        return "line_number";
    }
    if (sort_by == "timestamp" || sort_by == "timestamp_sort" || sort_by == "timestampSort") {
        return "timestamp_sort";
    }
    if (sort_by == "severity") {
        return "severity";
    }
    throw core::ServiceError(core::ErrorCode::ValidationError,
                             "Invalid sortBy column: " + std::string(sort_by));
}

[[nodiscard]] const char* map_sort_dir(std::string_view sort_order) {
    if (sort_order.empty() || sort_order == "asc" || sort_order == "ASC") {
        return "ASC";
    }
    if (sort_order == "desc" || sort_order == "DESC") {
        return "DESC";
    }
    throw core::ServiceError(core::ErrorCode::ValidationError,
                             "Invalid sortOrder (expected asc or desc)");
}

[[nodiscard]] core::LogRecord map_log_row(const SqliteStatement& stmt) {
    core::LogRecord rec;
    rec.id = stmt.column_int64(0);
    rec.job_id = stmt.column_text(1);
    rec.line_number = static_cast<std::uint64_t>(stmt.column_int64(2));
    rec.source_format = stmt.column_text(3);
    rec.is_malformed = stmt.column_int(4) != 0;

    if (!stmt.is_null(5)) {
        core::LogTimestamp ts;
        ts.raw = stmt.column_text(5);
        ts.iso_utc = stmt.column_optional_text(6);
        ts.sort_key = stmt.column_optional_text(7).value_or("");
        ts.hour_bucket = stmt.column_optional_text(8).value_or("");
        rec.timestamp = std::move(ts);
    }

    rec.hostname = stmt.column_text(9);
    rec.process_name = stmt.column_text(10);
    if (const auto pid_opt = stmt.column_optional_int64(11); pid_opt.has_value()) {
        rec.pid = static_cast<std::int32_t>(*pid_opt);
    }
    rec.severity = core::parse_severity(stmt.column_text(12)).value_or(core::Severity::Unknown);
    rec.event_type = core::parse_security_event(stmt.column_text(13))
                         .value_or(core::SecurityEventType::Unrecognized);
    rec.username = stmt.column_optional_text(14);
    rec.source_ip = stmt.column_optional_text(15);
    if (const auto port_opt = stmt.column_optional_int64(16); port_opt.has_value()) {
        rec.source_port = static_cast<std::uint16_t>(*port_opt);
    }
    rec.message = stmt.column_text(17);
    rec.raw_line = stmt.column_text(18);
    return rec;
}

constexpr const char* kSelectLogColumns = R"SQL(
    SELECT id, job_id, line_number, source_format, is_malformed,
           timestamp_raw, timestamp_iso, timestamp_sort, hour_bucket,
           hostname, process_name, pid, severity, event_type,
           username, source_ip, source_port, message, raw_line
    FROM log_records
)SQL";

} // namespace

SqliteLogRepository::SqliteLogRepository(std::shared_ptr<SqliteDatabase> db)
    : db_(std::move(db)) {}

void SqliteLogRepository::write_batch(const std::vector<core::LogRecord>& batch) {
    if (batch.empty()) {
        return;
    }

    db_->with_writer([&](SqliteConnection& conn) {
        SqliteTransaction tx(conn, true);
        SqliteStatement stmt(conn.handle(), R"SQL(
            INSERT INTO log_records (
                job_id, line_number, source_format, is_malformed,
                timestamp_raw, timestamp_iso, timestamp_sort, hour_bucket,
                hostname, process_name, pid, severity, event_type,
                username, source_ip, source_port, message, raw_line
            ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);
        )SQL");

        for (const auto& rec : batch) {
            stmt.reset();
            stmt.bind_text(1, rec.job_id);
            stmt.bind_int64(2, static_cast<std::int64_t>(rec.line_number));
            stmt.bind_text(3, rec.source_format);
            stmt.bind_int(4, rec.is_malformed ? 1 : 0);

            if (rec.timestamp.has_value()) {
                stmt.bind_text(5, rec.timestamp->raw);
                stmt.bind_optional_text(6, rec.timestamp->iso_utc);
                stmt.bind_text(7, rec.timestamp->sort_key);
                stmt.bind_text(8, rec.timestamp->hour_bucket);
            } else {
                stmt.bind_null(5);
                stmt.bind_null(6);
                stmt.bind_null(7);
                stmt.bind_null(8);
            }

            stmt.bind_text(9, rec.hostname);
            stmt.bind_text(10, rec.process_name);
            if (rec.pid.has_value()) {
                stmt.bind_int(11, *rec.pid);
            } else {
                stmt.bind_null(11);
            }
            stmt.bind_text(12, core::to_string(rec.severity));
            stmt.bind_text(13, core::to_string(rec.event_type));
            stmt.bind_optional_text(14, rec.username);
            stmt.bind_optional_text(15, rec.source_ip);
            if (rec.source_port.has_value()) {
                stmt.bind_int(16, static_cast<int>(*rec.source_port));
            } else {
                stmt.bind_null(16);
            }
            stmt.bind_text(17, rec.message);
            stmt.bind_text(18, rec.raw_line);

            (void)stmt.step();
        }

        tx.commit();
    });
}

std::optional<core::LogRecord> SqliteLogRepository::find_by_id(std::int64_t id) const {
    const SqliteConnection reader = db_->open_reader();
    const std::string sql = std::string(kSelectLogColumns) + " WHERE id = ?;";
    SqliteStatement stmt(reader.handle(), sql);
    stmt.bind_int64(1, id);
    if (stmt.step() == SqliteStatement::StepResult::Row) {
        return map_log_row(stmt);
    }
    return std::nullopt;
}

LogQueryResult SqliteLogRepository::query(const LogQueryFilter& filter) const {
    const char* order_col = map_sort_column(filter.sort_by);
    const char* order_dir = map_sort_dir(filter.sort_order);
    const std::size_t safe_page = std::max<std::size_t>(filter.page, 1);
    const std::size_t safe_limit = std::clamp<std::size_t>(filter.limit, 1, 500);
    const std::size_t offset = (safe_page - 1) * safe_limit;

    const BuiltWhereClause where = build_where_clause(filter);
    const SqliteConnection reader = db_->open_reader();

    LogQueryResult result;
    result.page = safe_page;
    result.limit = safe_limit;

    {
        const std::string count_sql = "SELECT COUNT(*) FROM log_records " + where.sql + ";";
        SqliteStatement count_stmt(reader.handle(), count_sql);
        for (std::size_t i = 0; i < where.params.size(); ++i) {
            count_stmt.bind_text(static_cast<int>(i + 1), where.params[i]);
        }
        if (count_stmt.step() == SqliteStatement::StepResult::Row) {
            result.total_count = static_cast<std::uint64_t>(count_stmt.column_int64(0));
        }
    }

    {
        const std::string select_sql = std::string(kSelectLogColumns) + " " + where.sql +
                                       " ORDER BY " + order_col + " " + order_dir +
                                       ", id ASC LIMIT ? OFFSET ?;";
        SqliteStatement stmt(reader.handle(), select_sql);
        int bind_idx = 1;
        for (const auto& p : where.params) {
            stmt.bind_text(bind_idx++, p);
        }
        stmt.bind_int64(bind_idx++, static_cast<std::int64_t>(safe_limit));
        stmt.bind_int64(bind_idx, static_cast<std::int64_t>(offset));

        while (stmt.step() == SqliteStatement::StepResult::Row) {
            result.items.push_back(map_log_row(stmt));
        }
    }

    return result;
}

std::vector<core::LogRecord> SqliteLogRepository::scan_after_id(const LogQueryFilter& filter,
                                                                std::int64_t after_id,
                                                                std::size_t batch_limit) const {
    const std::size_t safe_limit = std::clamp<std::size_t>(batch_limit, 1, 2000);
    const BuiltWhereClause where = build_where_clause(filter, after_id);
    const SqliteConnection reader = db_->open_reader();

    const std::string sql =
        std::string(kSelectLogColumns) + " " + where.sql + " ORDER BY id ASC LIMIT ?;";
    SqliteStatement stmt(reader.handle(), sql);

    int bind_idx = 1;
    for (const auto& p : where.params) {
        stmt.bind_text(bind_idx++, p);
    }
    stmt.bind_int64(bind_idx, static_cast<std::int64_t>(safe_limit));

    std::vector<core::LogRecord> rows;
    rows.reserve(safe_limit);
    while (stmt.step() == SqliteStatement::StepResult::Row) {
        rows.push_back(map_log_row(stmt));
    }
    return rows;
}

} // namespace log_analyzer::database
