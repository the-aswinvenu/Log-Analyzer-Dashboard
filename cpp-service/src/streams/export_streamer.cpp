#include "streams/export_streamer.hpp"
#include "http/string_utils.hpp"
#include "streams/bounded_byte_stream.hpp"

#include <array>
#include <cstdint>
#include <exception>
#include <string>
#include <utility>

namespace log_analyzer::streams {

ExportStreamer::ExportStreamer(std::shared_ptr<database::SqliteLogRepository> log_repo,
                               logging::Logger& logger)
    : log_repo_(std::move(log_repo)), logger_(logger) {}

ExportStreamer::~ExportStreamer() {
    shutdown();
}

void ExportStreamer::shutdown() noexcept {
    if (shutting_down_.exchange(true, std::memory_order_acq_rel)) {
        return;
    }
    shutdown_cts_.cancel();
    std::unique_lock<std::mutex> lock(mutex_);
    idle_cv_.wait(lock, [this]() { return active_exports_ == 0; });
}

void ExportStreamer::handle_export_request(const http::HttpRequestContext& /*ctx*/,
                                           web::http::http_request raw_request,
                                           const database::LogQueryFilter& filter,
                                           core::ExportFormat format) {
    if (shutting_down_.load(std::memory_order_acquire)) {
        raw_request.reply(web::http::status_codes::ServiceUnavailable,
                          "{\"success\":false,\"error\":{\"code\":\"SERVICE_BUSY\",\"message\":\"Server shutting down\"}}",
                          "application/json; charset=utf-8");
        return;
    }

    auto stream = std::make_shared<BoundedByteStream>(256 * 1024, 65536);
    auto request_cts = std::make_shared<pplx::cancellation_token_source>();
    std::array<pplx::cancellation_token, 2> tokens{
        request_cts->get_token(), shutdown_cts_.get_token()};
    auto linked_cts = std::make_shared<pplx::cancellation_token_source>(
        pplx::cancellation_token_source::create_linked_source(tokens.begin(), tokens.end()));
    const pplx::cancellation_token combined_token = linked_cts->get_token();

    {
        std::lock_guard<std::mutex> lock(mutex_);
        ++active_exports_;
    }

    web::http::http_response response(web::http::status_codes::OK);
    const std::string filename =
        std::string("logs-export.") + std::string(core::extension_for(format));
    response.headers().add(
        http::to_utility_string("Content-Disposition"),
        http::to_utility_string("attachment; filename=\"" + filename + "\""));
    response.headers().add(http::to_utility_string("Cache-Control"),
                           http::to_utility_string("no-store"));
    response.set_body(stream->create_istream(),
                      http::to_utility_string(core::content_type_for(format)));

    std::shared_ptr<database::SqliteLogRepository> repo = log_repo_;
    logging::Logger& logger = logger_;

    pplx::create_task([this, repo, &logger, stream, filter, format, linked_cts, combined_token]() {
        auto decrement_guard = [this]() {
            std::lock_guard<std::mutex> lock(mutex_);
            if (active_exports_ > 0) {
                --active_exports_;
            }
            if (active_exports_ == 0) {
                idle_cv_.notify_all();
            }
        };

        try {
            const std::string header = core::format_export_header(format);
            if (!header.empty()) {
                if (!stream->write_chunk(reinterpret_cast<const std::uint8_t*>(header.data()),
                                         header.size(), combined_token)) {
                    stream->close_write();
                    decrement_guard();
                    return;
                }
            }

            std::int64_t last_id = 0;
            constexpr std::size_t kBatchSize = 500;
            std::string chunk_buf;
            chunk_buf.reserve(64 * 1024);

            while (!combined_token.is_canceled()) {
                const auto rows = repo->scan_after_id(filter, last_id, kBatchSize);
                if (rows.empty()) {
                    break;
                }

                chunk_buf.clear();
                for (const auto& rec : rows) {
                    last_id = rec.id;
                    chunk_buf.append(core::format_export_record(format, rec));
                    if (chunk_buf.size() >= 64 * 1024) {
                        if (!stream->write_chunk(
                                reinterpret_cast<const std::uint8_t*>(chunk_buf.data()),
                                chunk_buf.size(), combined_token)) {
                            stream->close_write();
                            decrement_guard();
                            return;
                        }
                        chunk_buf.clear();
                    }
                }

                if (!chunk_buf.empty()) {
                    if (!stream->write_chunk(
                            reinterpret_cast<const std::uint8_t*>(chunk_buf.data()),
                            chunk_buf.size(), combined_token)) {
                        stream->close_write();
                        decrement_guard();
                        return;
                    }
                }
            }

            stream->close_write();
        } catch (const std::exception& ex) {
            logger.error("export", std::string("Streaming export error: ") + ex.what());
            stream->fail_write(std::current_exception());
        } catch (...) {
            logger.error("export", "Unknown streaming export error");
            stream->fail_write(std::current_exception());
        }
        decrement_guard();
    });

    raw_request.reply(response).then([request_cts, stream, &logger](pplx::task<void> reply_task) {
        try {
            reply_task.get();
        } catch (const std::exception& ex) {
            logger.warn("export", std::string("Export client disconnected: ") + ex.what());
            request_cts->cancel();
            stream->close_read();
        } catch (...) {
            request_cts->cancel();
            stream->close_read();
        }
    });
}

} // namespace log_analyzer::streams
