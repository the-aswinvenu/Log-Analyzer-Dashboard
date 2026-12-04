#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace log_analyzer::core {

struct CountBucket {
    std::string key;
    std::uint64_t count{0};
};

struct TimelineBucket {
    std::string hour_bucket;
    std::string severity;
    std::uint64_t count{0};
};

struct AuthSummary {
    std::uint64_t ssh_success_count{0};
    std::uint64_t ssh_failure_count{0};
    std::uint64_t ssh_invalid_user_count{0};
    std::uint64_t ssh_repeated_failure_count{0};
    std::uint64_t sudo_command_count{0};
    std::uint64_t sudo_failure_count{0};
    std::vector<CountBucket> top_offending_ips;
    std::vector<CountBucket> top_targeted_users;
};

struct LogStatistics {
    std::uint64_t total_jobs{0};
    std::uint64_t completed_jobs{0};
    std::uint64_t failed_jobs{0};
    std::uint64_t total_records{0};
    std::uint64_t parsed_records{0};
    std::uint64_t malformed_records{0};
    std::uint64_t unrecognized_records{0};

    std::vector<CountBucket> severity_distribution;
    std::vector<CountBucket> event_distribution;
    std::vector<CountBucket> top_processes;
    std::vector<CountBucket> top_hosts;
    AuthSummary auth_summary;
    std::vector<TimelineBucket> timeline;
};

struct StatisticsFilter {
    std::optional<std::string> job_id;
    std::optional<std::string> from;
    std::optional<std::string> to;
};

} // namespace log_analyzer::core
