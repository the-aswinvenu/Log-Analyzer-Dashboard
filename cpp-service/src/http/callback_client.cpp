#include "http/callback_client.hpp"
#include "http/json_codec.hpp"
#include "http/string_utils.hpp"

#include <cpprest/http_client.h>

#include <chrono>
#include <exception>
#include <thread>
#include <utility>

namespace log_analyzer::http {

namespace {

[[nodiscard]] web::json::value serialize_callback_payload(const JobCallbackPayload& payload) {
    web::json::value body = web::json::value::object();
    body[to_utility_string("jobId")] = json_string(payload.job_id);
    body[to_utility_string("uploadId")] = json_string(payload.upload_id);
    body[to_utility_string("status")] = json_string(payload.status);
    body[to_utility_string("totalLines")] = web::json::value::number(payload.total_lines);
    body[to_utility_string("parsedLines")] = web::json::value::number(payload.parsed_lines);
    body[to_utility_string("malformedLines")] = web::json::value::number(payload.malformed_lines);
    body[to_utility_string("unrecognizedLines")] =
        web::json::value::number(payload.unrecognized_lines);
    body[to_utility_string("errorMessage")] = payload.error_message.has_value()
                                                  ? json_string(*payload.error_message)
                                                  : web::json::value::null();
    body[to_utility_string("completedAt")] = json_string(payload.completed_at);
    return body;
}

} // namespace

CppRestCallbackClient::CppRestCallbackClient(config::ExpressConfig config, logging::Logger& logger)
    : config_(std::move(config)), logger_(logger) {}

bool CppRestCallbackClient::notify_job_status(const JobCallbackPayload& payload) noexcept {
    constexpr int kMaxAttempts = 3;

    try {
        web::http::client::http_client_config client_cfg;
        client_cfg.set_timeout(std::chrono::seconds(5));

        web::http::client::http_client client(to_utility_string(config_.base_url), client_cfg);
        const std::string serialized = to_utf8(serialize_callback_payload(payload).serialize());

        for (int attempt = 1; attempt <= kMaxAttempts; ++attempt) {
            try {
                web::http::http_request req(web::http::methods::POST);
                req.set_request_uri(to_utility_string(config_.callback_endpoint));
                req.set_body(serialized, "application/json; charset=utf-8");

                // Using a task continuation handles status inspection and ensures
                // HTTP transport exceptions are captured cleanly rather than crashing.
                const bool delivered =
                    client.request(req)
                        .then([this, &payload, attempt](
                                  pplx::task<web::http::http_response> resp_task) {
                            const web::http::http_response response = resp_task.get();
                            const auto status = response.status_code();
                            // Consume response body to allow clean connection reuse / closure.
                            (void)response.extract_vector().get();

                            if (status >= 200 && status < 300) {
                                logger_.info("callback",
                                             "Delivered job callback [jobId=" + payload.job_id +
                                                 ", status=" + payload.status +
                                                 ", http=" + std::to_string(status) + "]");
                                return true;
                            }

                            logger_.warn("callback",
                                         "Express callback rejected [jobId=" + payload.job_id +
                                             ", attempt=" + std::to_string(attempt) +
                                             ", http=" + std::to_string(status) + "]");
                            return false;
                        })
                        .get();

                if (delivered) {
                    return true;
                }
            } catch (const std::exception& ex) {
                logger_.warn("callback",
                             "Express callback attempt " + std::to_string(attempt) +
                                 " failed [jobId=" + payload.job_id + "]: " + ex.what());
            }

            if (attempt < kMaxAttempts) {
                std::this_thread::sleep_for(std::chrono::milliseconds(150 * attempt));
            }
        }
    } catch (const std::exception& ex) {
        logger_.error("callback",
                      "Fatal error preparing Express callback [jobId=" + payload.job_id +
                          "]: " + ex.what());
    } catch (...) {
        logger_.error("callback", "Unknown error preparing Express callback.");
    }

    return false;
}

} // namespace log_analyzer::http
