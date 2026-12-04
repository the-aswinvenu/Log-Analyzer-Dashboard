#include "jobs/job_service.hpp"
#include "core/service_error.hpp"
#include "streams/bounded_byte_stream.hpp"
#include "streams/chunked_file_reader.hpp"
#include "streams/line_framer.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <exception>
#include <iomanip>
#include <sstream>
#include <utility>
#include <vector>

namespace log_analyzer::jobs {

namespace {

[[nodiscard]] bool is_valid_job_id(std::string_view id) noexcept {
    if (id.size() < 4 || id.size() > 128) {
        return false;
    }
    for (unsigned char ch : id) {
        if (std::isalnum(ch) == 0 && ch != '-' && ch != '_') {
            return false;
        }
    }
    return true;
}

} // namespace

JobService::JobService(config::AppConfig config,
                       std::shared_ptr<IJobStore> store,
                       std::shared_ptr<JobExecutor> executor,
                       std::shared_ptr<http::ICallbackClient> callback_client,
                       logging::Logger& logger,
                       StreamProcessorFn custom_processor)
    : config_(std::move(config)),
      upload_resolver_(config_.storage.upload_directory, config_.processing.maximum_file_size),
      store_(std::move(store)),
      executor_(std::move(executor)),
      callback_client_(std::move(callback_client)),
      logger_(logger),
      processor_(std::move(custom_processor)) {}

std::string JobService::current_utc_timestamp() {
    const auto now = std::chrono::system_clock::now();
    const auto now_time = std::chrono::system_clock::to_time_t(now);
    std::tm utc_tm{};
#ifdef _WIN32
    gmtime_s(&utc_tm, &now_time);
#else
    gmtime_r(&now_time, &utc_tm);
#endif
    std::ostringstream oss;
    oss << std::put_time(&utc_tm, "%Y-%m-%dT%H:%M:%SZ");
    return oss.str();
}

JobRecord JobService::submit_job(const JobSubmissionRequest& request) {
    if (!is_valid_job_id(request.job_id)) {
        throw core::ServiceError(core::ErrorCode::ValidationError,
                                 "Invalid jobId format (expected 4-128 alphanumeric/'-'/'_' chars)");
    }
    if (request.original_filename.empty()) {
        throw core::ServiceError(core::ErrorCode::ValidationError,
                                 "originalFilename must not be empty");
    }

    // Validate opaque uploadId and file existence/size BEFORE queueing work.
    const ResolvedUpload resolved = upload_resolver_.resolve(request.upload_id);

    JobRecord job;
    job.job_id = request.job_id;
    job.upload_id = resolved.upload_id;
    job.original_filename = request.original_filename;
    job.file_size_bytes = resolved.file_size_bytes;
    job.status = JobStatus::Pending;
    job.created_at = current_utc_timestamp();

    store_->create_job(job);

    std::weak_ptr<JobService> weak_self = weak_from_this();
    try {
        executor_->submit([weak_self, job, resolved](const pplx::cancellation_token& token) {
            if (auto self = weak_self.lock()) {
                self->execute_job(job, resolved, token);
            }
        });
    } catch (...) {
        // Ensure a job rejected due to full queue/shutdown does not stay orphaned as PENDING.
        store_->mark_failed(job.job_id, ProcessingCounts{},
                            "Service busy: job could not be queued",
                            current_utc_timestamp());
        throw;
    }

    logger_.info("jobs",
                 "Accepted job [jobId=" + job.job_id + ", uploadId=" + job.upload_id +
                     ", bytes=" + std::to_string(job.file_size_bytes) + "]");
    return job;
}

void JobService::execute_job(const JobRecord& initial_job,
                             const ResolvedUpload& resolved,
                             const pplx::cancellation_token& token) {
    ProcessingCounts counts;
    try {
        if (token.is_canceled()) {
            throw core::ServiceError(core::ErrorCode::Cancelled,
                                     "Job cancelled before processing started");
        }

        store_->mark_processing(initial_job.job_id, current_utc_timestamp());
        logger_.info("jobs", "Started processing [jobId=" + initial_job.job_id + "]");

        if (processor_) {
            counts = processor_(initial_job.job_id, resolved, token);
        } else {
            counts = count_lines_streaming(resolved, token);
        }

        const std::string completed_at = current_utc_timestamp();
        store_->mark_completed(initial_job.job_id, counts, completed_at);

        logger_.info("jobs",
                     "Completed job [jobId=" + initial_job.job_id +
                         ", totalLines=" + std::to_string(counts.total_lines) +
                         ", parsed=" + std::to_string(counts.parsed_lines) +
                         ", malformed=" + std::to_string(counts.malformed_lines) + "]");

        if (callback_client_) {
            http::JobCallbackPayload payload;
            payload.job_id = initial_job.job_id;
            payload.upload_id = initial_job.upload_id;
            payload.status = "COMPLETED";
            payload.total_lines = counts.total_lines;
            payload.parsed_lines = counts.parsed_lines;
            payload.malformed_lines = counts.malformed_lines;
            payload.unrecognized_lines = counts.unrecognized_lines;
            payload.completed_at = completed_at;
            (void)callback_client_->notify_job_status(payload);
        }
    } catch (const std::exception& ex) {
        const std::string completed_at = current_utc_timestamp();
        store_->mark_failed(initial_job.job_id, counts, ex.what(), completed_at);
        logger_.error("jobs",
                      "Job failed [jobId=" + initial_job.job_id + "]: " + ex.what());

        if (callback_client_) {
            http::JobCallbackPayload payload;
            payload.job_id = initial_job.job_id;
            payload.upload_id = initial_job.upload_id;
            payload.status = "FAILED";
            payload.total_lines = counts.total_lines;
            payload.parsed_lines = counts.parsed_lines;
            payload.malformed_lines = counts.malformed_lines;
            payload.unrecognized_lines = counts.unrecognized_lines;
            payload.error_message = std::string(ex.what());
            payload.completed_at = completed_at;
            (void)callback_client_->notify_job_status(payload);
        }
    } catch (...) {
        const std::string completed_at = current_utc_timestamp();
        store_->mark_failed(initial_job.job_id, counts, "Unknown internal failure", completed_at);
        logger_.error("jobs", "Job failed with unknown exception [jobId=" + initial_job.job_id + "]");
    }
}

ProcessingCounts JobService::count_lines_streaming(const ResolvedUpload& upload,
                                                   const pplx::cancellation_token& token) const {
    const std::size_t chunk_size = config_.processing.read_buffer_size;
    const std::size_t buffer_cap = std::max<std::size_t>(chunk_size * 8, 256 * 1024);

    auto stream = std::make_shared<streams::BoundedByteStream>(buffer_cap, chunk_size);
    const streams::ChunkedFileReader reader(chunk_size, config_.processing.maximum_file_size);

    // Run producer asynchronously so `LineFramer` consumes chunks concurrently under backpressure.
    pplx::task<void> producer = pplx::create_task([&reader, upload, stream, token]() {
        (void)reader.stream_into(upload.file_path, *stream, token);
    });

    ProcessingCounts counts;
    streams::LineFramer framer(1024 * 1024, [&counts](streams::LineFramer::FramedLine line) {
        ++counts.total_lines;
        if (line.truncated) {
            ++counts.malformed_lines;
        } else {
            ++counts.parsed_lines;
        }
    });

    std::exception_ptr consumer_error;
    try {
        std::vector<std::uint8_t> buf(chunk_size);
        while (true) {
            if (token.is_canceled()) {
                throw core::ServiceError(core::ErrorCode::Cancelled,
                                         "Job cancelled while consuming stream");
            }
            const std::size_t n = stream->read_chunk(buf, buf.size());
            if (n == 0) {
                break;
            }
            framer.feed(std::string_view(reinterpret_cast<const char*>(buf.data()), n));
        }
        framer.finish();
    } catch (...) {
        consumer_error = std::current_exception();
        stream->close_read();
    }

    // Always join the producer task so exceptions are observed and `stream`/`reader` outlive it.
    std::exception_ptr producer_error;
    try {
        producer.get();
    } catch (...) {
        producer_error = std::current_exception();
    }

    if (consumer_error) {
        std::rethrow_exception(consumer_error);
    }
    if (producer_error) {
        std::rethrow_exception(producer_error);
    }

    return counts;
}

std::optional<JobRecord> JobService::get_job(const std::string& job_id) const {
    return store_->find_by_id(job_id);
}

JobListResult JobService::list_jobs(std::size_t limit,
                                    std::size_t offset,
                                    std::optional<JobStatus> status_filter) const {
    return store_->list_jobs(limit, offset, status_filter);
}

} // namespace log_analyzer::jobs
