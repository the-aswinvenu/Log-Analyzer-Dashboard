#pragma once

#include "config/config.hpp"
#include "http/callback_client.hpp"
#include "jobs/job_executor.hpp"
#include "jobs/job_store.hpp"
#include "jobs/job_types.hpp"
#include "jobs/upload_resolver.hpp"
#include "logging/logger.hpp"

#include <pplx/pplxtasks.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace log_analyzer::jobs {

/**
 * @brief Stream processor callback invoked per job by `JobService`.
 *
 * Stage 1 uses the built-in bounded line counter; Stage 2 plugs in the full
 * parser + security classifier + batched SQLite sink (`LogPipeline`).
 */
using StreamProcessorFn = std::function<ProcessingCounts(
    const std::string& job_id,
    const ResolvedUpload& upload,
    const pplx::cancellation_token& token)>;

/**
 * @brief Coordinates job validation, bounded async submission, state transitions,
 *        streaming execution, and Express completion callbacks.
 */
class JobService : public std::enable_shared_from_this<JobService> {
public:
    JobService(config::AppConfig config,
               std::shared_ptr<IJobStore> store,
               std::shared_ptr<JobExecutor> executor,
               std::shared_ptr<http::ICallbackClient> callback_client,
               logging::Logger& logger,
               StreamProcessorFn custom_processor = nullptr);

    /**
     * @brief Validates `jobId` & `uploadId`, records `PENDING` job, and schedules execution.
     */
    [[nodiscard]] JobRecord submit_job(const JobSubmissionRequest& request);

    [[nodiscard]] std::optional<JobRecord> get_job(const std::string& job_id) const;
    [[nodiscard]] JobListResult list_jobs(
        std::size_t limit,
        std::size_t offset,
        std::optional<JobStatus> status_filter = std::nullopt) const;

    /**
     * @brief Default Stage 1 processor: streams file via `BoundedByteStream` + `LineFramer`.
     */
    [[nodiscard]] ProcessingCounts count_lines_streaming(
        const ResolvedUpload& upload,
        const pplx::cancellation_token& token) const;

    [[nodiscard]] static std::string current_utc_timestamp();

private:
    void execute_job(const JobRecord& initial_job,
                     const ResolvedUpload& resolved,
                     const pplx::cancellation_token& token);

    config::AppConfig config_;
    UploadResolver upload_resolver_;
    std::shared_ptr<IJobStore> store_;
    std::shared_ptr<JobExecutor> executor_;
    std::shared_ptr<http::ICallbackClient> callback_client_;
    logging::Logger& logger_;
    StreamProcessorFn processor_;
};

} // namespace log_analyzer::jobs
