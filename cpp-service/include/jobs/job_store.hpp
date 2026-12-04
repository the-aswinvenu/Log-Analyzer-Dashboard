#pragma once

#include "jobs/job_types.hpp"

#include <cstddef>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace log_analyzer::jobs {

struct JobListResult {
    std::vector<JobRecord> items;
    std::uint64_t total_count{0};
};

/**
 * @brief Persistence abstraction for job state transitions.
 *
 * Stage 1 uses `InMemoryJobStore`; Stage 2 (Module 15) swaps in `SqliteJobRepository`
 * implementing this exact contract without modifying `JobService` or HTTP routes.
 */
class IJobStore {
public:
    virtual ~IJobStore() = default;

    virtual void create_job(const JobRecord& job) = 0;
    virtual void mark_processing(const std::string& job_id, const std::string& started_at) = 0;
    virtual void mark_completed(const std::string& job_id,
                                const ProcessingCounts& counts,
                                const std::string& completed_at) = 0;
    virtual void mark_failed(const std::string& job_id,
                             const ProcessingCounts& counts,
                             const std::string& error_message,
                             const std::string& completed_at) = 0;
    [[nodiscard]] virtual std::optional<JobRecord> find_by_id(const std::string& job_id) const = 0;
    [[nodiscard]] virtual JobListResult list_jobs(
        std::size_t limit,
        std::size_t offset,
        std::optional<JobStatus> status_filter = std::nullopt) const = 0;
};

/**
 * @brief Thread-safe in-memory `IJobStore` used during Stage 1 and isolated unit tests.
 */
class InMemoryJobStore final : public IJobStore {
public:
    void create_job(const JobRecord& job) override;
    void mark_processing(const std::string& job_id, const std::string& started_at) override;
    void mark_completed(const std::string& job_id,
                        const ProcessingCounts& counts,
                        const std::string& completed_at) override;
    void mark_failed(const std::string& job_id,
                     const ProcessingCounts& counts,
                     const std::string& error_message,
                     const std::string& completed_at) override;
    [[nodiscard]] std::optional<JobRecord> find_by_id(const std::string& job_id) const override;
    [[nodiscard]] JobListResult list_jobs(
        std::size_t limit,
        std::size_t offset,
        std::optional<JobStatus> status_filter = std::nullopt) const override;

private:
    mutable std::mutex mutex_;
    std::unordered_map<std::string, JobRecord> jobs_;
    std::vector<std::string> insertion_order_;
};

} // namespace log_analyzer::jobs
