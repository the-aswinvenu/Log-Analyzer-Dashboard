#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace log_analyzer::jobs {

enum class JobStatus {
    Pending,
    Processing,
    Completed,
    Failed,
};

[[nodiscard]] inline std::string_view to_string(JobStatus status) noexcept {
    switch (status) {
    case JobStatus::Pending:
        return "PENDING";
    case JobStatus::Processing:
        return "PROCESSING";
    case JobStatus::Completed:
        return "COMPLETED";
    case JobStatus::Failed:
        return "FAILED";
    }
    return "FAILED";
}

[[nodiscard]] inline bool is_terminal(JobStatus status) noexcept {
    return status == JobStatus::Completed || status == JobStatus::Failed;
}

[[nodiscard]] inline std::optional<JobStatus> parse_job_status(std::string_view raw) noexcept {
    if (raw == "PENDING") {
        return JobStatus::Pending;
    }
    if (raw == "PROCESSING") {
        return JobStatus::Processing;
    }
    if (raw == "COMPLETED") {
        return JobStatus::Completed;
    }
    if (raw == "FAILED") {
        return JobStatus::Failed;
    }
    return std::nullopt;
}

struct ProcessingCounts {
    std::uint64_t total_lines{0};
    std::uint64_t parsed_lines{0};
    std::uint64_t malformed_lines{0};
    std::uint64_t unrecognized_lines{0};
};

struct JobRecord {
    std::string job_id;
    std::string upload_id;
    std::string original_filename;
    std::uint64_t file_size_bytes{0};
    JobStatus status{JobStatus::Pending};
    ProcessingCounts counts{};
    std::optional<std::string> error_message;
    std::string created_at;
    std::optional<std::string> started_at;
    std::optional<std::string> completed_at;
};

struct JobSubmissionRequest {
    std::string job_id;
    std::string upload_id;
    std::string original_filename;
};

} // namespace log_analyzer::jobs
