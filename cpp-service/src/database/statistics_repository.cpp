#include "database/statistics_repository.hpp"

#include <utility>
#include <vector>

namespace log_analyzer::database {

namespace {

struct StatsWhere {
    std::string sql{"WHERE 1=1"};
    std::vector<std::string> params;
};

[[nodiscard]] StatsWhere build_record_where(const core::StatisticsFilter& filter) {
    StatsWhere w;
    if (filter.job_id.has_value() && !filter.job_id->empty()) {
        w.sql += " AND job_id = ?";
        w.params.push_back(*filter.job_id);
    }
    if (filter.from.has_value() && !filter.from->empty()) {
        w.sql += " AND timestamp_sort >= ?";
        w.params.push_back(*filter.from);
    }
    if (filter.to.has_value() && !filter.to->empty()) {
        w.sql += " AND timestamp_sort <= ?";
        w.params.push_back(*filter.to);
    }
    return w;
}

void bind_params(SqliteStatement& stmt, const std::vector<std::string>& params) {
    for (std::size_t i = 0; i < params.size(); ++i) {
        stmt.bind_text(static_cast<int>(i + 1), params[i]);
    }
}

[[nodiscard]] std::vector<core::CountBucket> fetch_count_buckets(
    const SqliteConnection& conn,
    const std::string& sql,
    const std::vector<std::string>& params) {
    SqliteStatement stmt(conn.handle(), sql);
    bind_params(stmt, params);
    std::vector<core::CountBucket> buckets;
    while (stmt.step() == SqliteStatement::StepResult::Row) {
        buckets.push_back(core::CountBucket{
            stmt.column_text(0), static_cast<std::uint64_t>(stmt.column_int64(1))});
    }
    return buckets;
}

} // namespace

SqliteStatisticsRepository::SqliteStatisticsRepository(std::shared_ptr<SqliteDatabase> db)
    : db_(std::move(db)) {}

core::LogStatistics SqliteStatisticsRepository::compute(const core::StatisticsFilter& filter) const {
    const SqliteConnection reader = db_->open_reader();
    core::LogStatistics stats;

    // 1. Job totals (optionally scoped to a single job_id).
    {
        std::string job_sql =
            "SELECT COUNT(*), "
            "SUM(CASE WHEN status = 'COMPLETED' THEN 1 ELSE 0 END), "
            "SUM(CASE WHEN status = 'FAILED' THEN 1 ELSE 0 END) "
            "FROM processing_jobs";
        if (filter.job_id.has_value() && !filter.job_id->empty()) {
            job_sql += " WHERE job_id = ?";
        }
        job_sql += ";";

        SqliteStatement stmt(reader.handle(), job_sql);
        if (filter.job_id.has_value() && !filter.job_id->empty()) {
            stmt.bind_text(1, *filter.job_id);
        }
        if (stmt.step() == SqliteStatement::StepResult::Row) {
            stats.total_jobs = static_cast<std::uint64_t>(stmt.column_int64(0));
            stats.completed_jobs =
                static_cast<std::uint64_t>(stmt.column_optional_int64(1).value_or(0));
            stats.failed_jobs =
                static_cast<std::uint64_t>(stmt.column_optional_int64(2).value_or(0));
        }
    }

    const StatsWhere where = build_record_where(filter);

    // 2. Record parse counts.
    {
        const std::string sql =
            "SELECT COUNT(*), "
            "SUM(CASE WHEN is_malformed = 0 THEN 1 ELSE 0 END), "
            "SUM(CASE WHEN is_malformed = 1 THEN 1 ELSE 0 END), "
            "SUM(CASE WHEN is_malformed = 0 AND event_type = 'UNRECOGNIZED' THEN 1 ELSE 0 END) "
            "FROM log_records " +
            where.sql + ";";
        SqliteStatement stmt(reader.handle(), sql);
        bind_params(stmt, where.params);
        if (stmt.step() == SqliteStatement::StepResult::Row) {
            stats.total_records = static_cast<std::uint64_t>(stmt.column_int64(0));
            stats.parsed_records =
                static_cast<std::uint64_t>(stmt.column_optional_int64(1).value_or(0));
            stats.malformed_records =
                static_cast<std::uint64_t>(stmt.column_optional_int64(2).value_or(0));
            stats.unrecognized_records =
                static_cast<std::uint64_t>(stmt.column_optional_int64(3).value_or(0));
        }
    }

    // 3. Severity & Event distributions.
    stats.severity_distribution = fetch_count_buckets(
        reader,
        "SELECT severity, COUNT(*) AS cnt FROM log_records " + where.sql +
            " GROUP BY severity ORDER BY cnt DESC;",
        where.params);

    stats.event_distribution = fetch_count_buckets(
        reader,
        "SELECT event_type, COUNT(*) AS cnt FROM log_records " + where.sql +
            " GROUP BY event_type ORDER BY cnt DESC;",
        where.params);

    // 4. Top processes and top hosts.
    stats.top_processes = fetch_count_buckets(
        reader,
        "SELECT process_name, COUNT(*) AS cnt FROM log_records " + where.sql +
            " AND process_name != '' GROUP BY process_name ORDER BY cnt DESC LIMIT 10;",
        where.params);

    stats.top_hosts = fetch_count_buckets(
        reader,
        "SELECT hostname, COUNT(*) AS cnt FROM log_records " + where.sql +
            " AND hostname != '' GROUP BY hostname ORDER BY cnt DESC LIMIT 10;",
        where.params);

    // 5. Auth / SSH summary.
    {
        const std::string sql =
            "SELECT "
            "SUM(CASE WHEN event_type = 'SSH_LOGIN_SUCCESS' THEN 1 ELSE 0 END), "
            "SUM(CASE WHEN event_type = 'SSH_LOGIN_FAILURE' THEN 1 ELSE 0 END), "
            "SUM(CASE WHEN event_type = 'SSH_INVALID_USER' THEN 1 ELSE 0 END), "
            "SUM(CASE WHEN event_type = 'SSH_REPEATED_FAILURE' THEN 1 ELSE 0 END), "
            "SUM(CASE WHEN event_type = 'SUDO_COMMAND' THEN 1 ELSE 0 END), "
            "SUM(CASE WHEN event_type = 'SUDO_FAILURE' THEN 1 ELSE 0 END) "
            "FROM log_records " +
            where.sql + ";";
        SqliteStatement stmt(reader.handle(), sql);
        bind_params(stmt, where.params);
        if (stmt.step() == SqliteStatement::StepResult::Row) {
            stats.auth_summary.ssh_success_count =
                static_cast<std::uint64_t>(stmt.column_optional_int64(0).value_or(0));
            stats.auth_summary.ssh_failure_count =
                static_cast<std::uint64_t>(stmt.column_optional_int64(1).value_or(0));
            stats.auth_summary.ssh_invalid_user_count =
                static_cast<std::uint64_t>(stmt.column_optional_int64(2).value_or(0));
            stats.auth_summary.ssh_repeated_failure_count =
                static_cast<std::uint64_t>(stmt.column_optional_int64(3).value_or(0));
            stats.auth_summary.sudo_command_count =
                static_cast<std::uint64_t>(stmt.column_optional_int64(4).value_or(0));
            stats.auth_summary.sudo_failure_count =
                static_cast<std::uint64_t>(stmt.column_optional_int64(5).value_or(0));
        }
    }

    stats.auth_summary.top_offending_ips = fetch_count_buckets(
        reader,
        "SELECT source_ip, COUNT(*) AS cnt FROM log_records " + where.sql +
            " AND source_ip IS NOT NULL AND event_type IN "
            "('SSH_LOGIN_FAILURE', 'SSH_INVALID_USER', 'SSH_REPEATED_FAILURE') "
            "GROUP BY source_ip ORDER BY cnt DESC LIMIT 10;",
        where.params);

    stats.auth_summary.top_targeted_users = fetch_count_buckets(
        reader,
        "SELECT username, COUNT(*) AS cnt FROM log_records " + where.sql +
            " AND username IS NOT NULL AND event_type IN "
            "('SSH_LOGIN_FAILURE', 'SSH_INVALID_USER', 'SSH_REPEATED_FAILURE', 'SUDO_FAILURE') "
            "GROUP BY username ORDER BY cnt DESC LIMIT 10;",
        where.params);

    // 6. Hourly activity timeline.
    {
        const std::string sql =
            "SELECT hour_bucket, severity, COUNT(*) AS cnt FROM log_records " + where.sql +
            " AND hour_bucket IS NOT NULL AND hour_bucket != '' "
            "GROUP BY hour_bucket, severity ORDER BY hour_bucket ASC;";
        SqliteStatement stmt(reader.handle(), sql);
        bind_params(stmt, where.params);
        while (stmt.step() == SqliteStatement::StepResult::Row) {
            stats.timeline.push_back(core::TimelineBucket{
                stmt.column_text(0), stmt.column_text(1),
                static_cast<std::uint64_t>(stmt.column_int64(2))});
        }
    }

    return stats;
}

} // namespace log_analyzer::database
