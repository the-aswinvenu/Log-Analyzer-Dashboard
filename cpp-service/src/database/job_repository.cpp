#include "database/job_repository.hpp"
#include "core/service_error.hpp"

#include <utility>

namespace log_analyzer::database {

namespace {

[[nodiscard]] jobs::JobRecord map_job_row(const SqliteStatement& stmt) {
    jobs::JobRecord rec;
    rec.job_id = stmt.column_text(0);
    rec.upload_id = stmt.column_text(1);
    rec.original_filename = stmt.column_text(2);
    rec.file_size_bytes = static_cast<std::uint64_t>(stmt.column_int64(3));
    rec.status = jobs::parse_job_status(stmt.column_text(4)).value_or(jobs::JobStatus::Failed);
    rec.counts.total_lines = static_cast<std::uint64_t>(stmt.column_int64(5));
    rec.counts.parsed_lines = static_cast<std::uint64_t>(stmt.column_int64(6));
    rec.counts.malformed_lines = static_cast<std::uint64_t>(stmt.column_int64(7));
    rec.counts.unrecognized_lines = static_cast<std::uint64_t>(stmt.column_int64(8));
    rec.error_message = stmt.column_optional_text(9);
    rec.created_at = stmt.column_text(10);
    rec.started_at = stmt.column_optional_text(11);
    rec.completed_at = stmt.column_optional_text(12);
    return rec;
}

} // namespace

SqliteJobRepository::SqliteJobRepository(std::shared_ptr<SqliteDatabase> db)
    : db_(std::move(db)) {}

void SqliteJobRepository::create_job(const jobs::JobRecord& job) {
    db_->with_writer([&](SqliteConnection& conn) {
        SqliteStatement stmt(conn.handle(), R"SQL(
            INSERT INTO processing_jobs (
                job_id, upload_id, original_filename, file_size_bytes, status,
                total_lines, parsed_lines, malformed_lines, unrecognized_lines,
                error_message, created_at, started_at, completed_at
            ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);
        )SQL");

        stmt.bind_text(1, job.job_id);
        stmt.bind_text(2, job.upload_id);
        stmt.bind_text(3, job.original_filename);
        stmt.bind_int64(4, static_cast<std::int64_t>(job.file_size_bytes));
        stmt.bind_text(5, jobs::to_string(job.status));
        stmt.bind_int64(6, static_cast<std::int64_t>(job.counts.total_lines));
        stmt.bind_int64(7, static_cast<std::int64_t>(job.counts.parsed_lines));
        stmt.bind_int64(8, static_cast<std::int64_t>(job.counts.malformed_lines));
        stmt.bind_int64(9, static_cast<std::int64_t>(job.counts.unrecognized_lines));
        stmt.bind_optional_text(10, job.error_message);
        stmt.bind_text(11, job.created_at);
        stmt.bind_optional_text(12, job.started_at);
        stmt.bind_optional_text(13, job.completed_at);

        (void)stmt.step();
    });
}

void SqliteJobRepository::mark_processing(const std::string& job_id,
                                          const std::string& started_at) {
    db_->with_writer([&](SqliteConnection& conn) {
        SqliteStatement stmt(conn.handle(), R"SQL(
            UPDATE processing_jobs
            SET status = 'PROCESSING', started_at = ?
            WHERE job_id = ? AND status = 'PENDING';
        )SQL");
        stmt.bind_text(1, started_at);
        stmt.bind_text(2, job_id);
        (void)stmt.step();
    });
}

void SqliteJobRepository::mark_completed(const std::string& job_id,
                                         const jobs::ProcessingCounts& counts,
                                         const std::string& completed_at) {
    db_->with_writer([&](SqliteConnection& conn) {
        SqliteStatement stmt(conn.handle(), R"SQL(
            UPDATE processing_jobs
            SET status = 'COMPLETED',
                total_lines = ?,
                parsed_lines = ?,
                malformed_lines = ?,
                unrecognized_lines = ?,
                completed_at = ?
            WHERE job_id = ? AND status IN ('PENDING', 'PROCESSING');
        )SQL");
        stmt.bind_int64(1, static_cast<std::int64_t>(counts.total_lines));
        stmt.bind_int64(2, static_cast<std::int64_t>(counts.parsed_lines));
        stmt.bind_int64(3, static_cast<std::int64_t>(counts.malformed_lines));
        stmt.bind_int64(4, static_cast<std::int64_t>(counts.unrecognized_lines));
        stmt.bind_text(5, completed_at);
        stmt.bind_text(6, job_id);
        (void)stmt.step();
    });
}

void SqliteJobRepository::mark_failed(const std::string& job_id,
                                      const jobs::ProcessingCounts& counts,
                                      const std::string& error_message,
                                      const std::string& completed_at) {
    db_->with_writer([&](SqliteConnection& conn) {
        SqliteStatement stmt(conn.handle(), R"SQL(
            UPDATE processing_jobs
            SET status = 'FAILED',
                total_lines = ?,
                parsed_lines = ?,
                malformed_lines = ?,
                unrecognized_lines = ?,
                error_message = ?,
                completed_at = ?
            WHERE job_id = ? AND status IN ('PENDING', 'PROCESSING');
        )SQL");
        stmt.bind_int64(1, static_cast<std::int64_t>(counts.total_lines));
        stmt.bind_int64(2, static_cast<std::int64_t>(counts.parsed_lines));
        stmt.bind_int64(3, static_cast<std::int64_t>(counts.malformed_lines));
        stmt.bind_int64(4, static_cast<std::int64_t>(counts.unrecognized_lines));
        stmt.bind_text(5, error_message);
        stmt.bind_text(6, completed_at);
        stmt.bind_text(7, job_id);
        (void)stmt.step();
    });
}

std::optional<jobs::JobRecord> SqliteJobRepository::find_by_id(const std::string& job_id) const {
    const SqliteConnection reader = db_->open_reader();
    SqliteStatement stmt(reader.handle(), R"SQL(
        SELECT job_id, upload_id, original_filename, file_size_bytes, status,
               total_lines, parsed_lines, malformed_lines, unrecognized_lines,
               error_message, created_at, started_at, completed_at
        FROM processing_jobs
        WHERE job_id = ?;
    )SQL");
    stmt.bind_text(1, job_id);
    if (stmt.step() == SqliteStatement::StepResult::Row) {
        return map_job_row(stmt);
    }
    return std::nullopt;
}

jobs::JobListResult SqliteJobRepository::list_jobs(
    std::size_t limit,
    std::size_t offset,
    std::optional<jobs::JobStatus> status_filter) const {
    const SqliteConnection reader = db_->open_reader();
    jobs::JobListResult result;

    if (status_filter.has_value()) {
        SqliteStatement count_stmt(
            reader.handle(), "SELECT COUNT(*) FROM processing_jobs WHERE status = ?;");
        count_stmt.bind_text(1, jobs::to_string(*status_filter));
        if (count_stmt.step() == SqliteStatement::StepResult::Row) {
            result.total_count = static_cast<std::uint64_t>(count_stmt.column_int64(0));
        }

        SqliteStatement stmt(reader.handle(), R"SQL(
            SELECT job_id, upload_id, original_filename, file_size_bytes, status,
                   total_lines, parsed_lines, malformed_lines, unrecognized_lines,
                   error_message, created_at, started_at, completed_at
            FROM processing_jobs
            WHERE status = ?
            ORDER BY rowid DESC
            LIMIT ? OFFSET ?;
        )SQL");
        stmt.bind_text(1, jobs::to_string(*status_filter));
        stmt.bind_int64(2, static_cast<std::int64_t>(limit));
        stmt.bind_int64(3, static_cast<std::int64_t>(offset));
        while (stmt.step() == SqliteStatement::StepResult::Row) {
            result.items.push_back(map_job_row(stmt));
        }
    } else {
        SqliteStatement count_stmt(reader.handle(), "SELECT COUNT(*) FROM processing_jobs;");
        if (count_stmt.step() == SqliteStatement::StepResult::Row) {
            result.total_count = static_cast<std::uint64_t>(count_stmt.column_int64(0));
        }

        SqliteStatement stmt(reader.handle(), R"SQL(
            SELECT job_id, upload_id, original_filename, file_size_bytes, status,
                   total_lines, parsed_lines, malformed_lines, unrecognized_lines,
                   error_message, created_at, started_at, completed_at
            FROM processing_jobs
            ORDER BY rowid DESC
            LIMIT ? OFFSET ?;
        )SQL");
        stmt.bind_int64(1, static_cast<std::int64_t>(limit));
        stmt.bind_int64(2, static_cast<std::int64_t>(offset));
        while (stmt.step() == SqliteStatement::StepResult::Row) {
            result.items.push_back(map_job_row(stmt));
        }
    }

    return result;
}

std::size_t SqliteJobRepository::recover_orphaned_jobs(const std::string& timestamp_utc) {
    return db_->with_writer([&](SqliteConnection& conn) {
        SqliteStatement stmt(conn.handle(), R"SQL(
            UPDATE processing_jobs
            SET status = 'FAILED',
                error_message = 'Service restarted before job completed',
                completed_at = ?
            WHERE status IN ('PENDING', 'PROCESSING');
        )SQL");
        stmt.bind_text(1, timestamp_utc);
        (void)stmt.step();
        return static_cast<std::size_t>(sqlite3_changes(conn.handle()));
    });
}

} // namespace log_analyzer::database
