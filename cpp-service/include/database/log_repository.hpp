#pragma once

#include "core/log_record.hpp"
#include "database/sqlite_connection.hpp"
#include "jobs/log_sink.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace log_analyzer::database {

struct LogQueryFilter {
    std::optional<std::string> job_id;
    std::optional<core::Severity> severity;
    std::optional<core::SecurityEventType> event_type;
    std::optional<std::string> process_name;
    std::optional<std::string> hostname;
    std::optional<std::string> source_ip;
    std::optional<std::string> username;
    std::optional<std::string> from;
    std::optional<std::string> to;
    std::optional<std::string> search;
    bool include_malformed{true};
    std::string sort_by{"id"};    // "id", "line_number", "timestamp_sort", "severity"
    std::string sort_order{"asc"}; // "asc", "desc"
    std::size_t page{1};
    std::size_t limit{50};
};

struct LogQueryResult {
    std::vector<core::LogRecord> items;
    std::uint64_t total_count{0};
    std::size_t page{1};
    std::size_t limit{50};
};

class SqliteLogRepository final : public jobs::ILogRecordSink {
public:
    explicit SqliteLogRepository(std::shared_ptr<SqliteDatabase> db);

    void write_batch(const std::vector<core::LogRecord>& batch) override;

    [[nodiscard]] std::optional<core::LogRecord> find_by_id(std::int64_t id) const;
    [[nodiscard]] LogQueryResult query(const LogQueryFilter& filter) const;

    /**
     * @brief Keyset-paginated scan (`id > after_id ORDER BY id ASC LIMIT ?`) used by
     *        Module 19 streaming exports so multi-million-row exports stay O(N) instead of O(N^2).
     */
    [[nodiscard]] std::vector<core::LogRecord> scan_after_id(const LogQueryFilter& filter,
                                                             std::int64_t after_id,
                                                             std::size_t batch_limit) const;

private:
    std::shared_ptr<SqliteDatabase> db_;
};

} // namespace log_analyzer::database
