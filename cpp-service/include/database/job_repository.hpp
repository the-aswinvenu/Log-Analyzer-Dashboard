#pragma once

#include "database/sqlite_connection.hpp"
#include "jobs/job_store.hpp"

#include <memory>
#include <string>

namespace log_analyzer::database {

/**
 * @brief SQLite implementation of `jobs::IJobStore` persisting into `processing_jobs`.
 */
class SqliteJobRepository final : public jobs::IJobStore {
public:
    explicit SqliteJobRepository(std::shared_ptr<SqliteDatabase> db);

    void create_job(const jobs::JobRecord& job) override;
    void mark_processing(const std::string& job_id, const std::string& started_at) override;
    void mark_completed(const std::string& job_id,
                        const jobs::ProcessingCounts& counts,
                        const std::string& completed_at) override;
    void mark_failed(const std::string& job_id,
                     const jobs::ProcessingCounts& counts,
                     const std::string& error_message,
                     const std::string& completed_at) override;

    [[nodiscard]] std::optional<jobs::JobRecord> find_by_id(const std::string& job_id) const override;
    [[nodiscard]] jobs::JobListResult list_jobs(
        std::size_t limit,
        std::size_t offset,
        std::optional<jobs::JobStatus> status_filter = std::nullopt) const override;

    /**
     * @brief Transitions stale `PENDING` / `PROCESSING` rows left behind after an unclean
     *        restart into `FAILED` so the UI never displays phantom active jobs.
     */
    std::size_t recover_orphaned_jobs(const std::string& timestamp_utc);

private:
    std::shared_ptr<SqliteDatabase> db_;
};

} // namespace log_analyzer::database
