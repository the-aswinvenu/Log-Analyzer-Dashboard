#pragma once

#include "core/export_formatter.hpp"
#include "database/log_repository.hpp"
#include "http/http_types.hpp"
#include "logging/logger.hpp"

#include <cpprest/http_msg.h>
#include <pplx/pplxtasks.h>

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <memory>
#include <mutex>

namespace log_analyzer::streams {

/**
 * @brief Streams filtered `log_records` incrementally as TXT, CSV, or JSONL over a
 *        bounded `BoundedByteStream` without loading full exports into memory.
 */
class ExportStreamer {
public:
    ExportStreamer(std::shared_ptr<database::SqliteLogRepository> log_repo,
                   logging::Logger& logger);
    ~ExportStreamer();

    void handle_export_request(const http::HttpRequestContext& ctx,
                               web::http::http_request raw_request,
                               const database::LogQueryFilter& filter,
                               core::ExportFormat format);

    void shutdown() noexcept;

private:
    std::shared_ptr<database::SqliteLogRepository> log_repo_;
    logging::Logger& logger_;
    pplx::cancellation_token_source shutdown_cts_;
    std::atomic<bool> shutting_down_{false};
    std::mutex mutex_;
    std::condition_variable idle_cv_;
    std::size_t active_exports_{0};
};

} // namespace log_analyzer::streams
