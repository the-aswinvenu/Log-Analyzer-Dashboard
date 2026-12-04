#pragma once

#include "config/config.hpp"
#include "logging/logger.hpp"

#include <cstdint>
#include <optional>
#include <string>

namespace log_analyzer::http {

/**
 * @brief Library-agnostic job completion/failure callback payload sent to Express.
 */
struct JobCallbackPayload {
    std::string job_id;
    std::string upload_id;
    std::string status; // "COMPLETED" or "FAILED"
    std::uint64_t total_lines{0};
    std::uint64_t parsed_lines{0};
    std::uint64_t malformed_lines{0};
    std::uint64_t unrecognized_lines{0};
    std::optional<std::string> error_message;
    std::string completed_at;
};

/**
 * @brief Abstract outbound notification interface (decouples JobService from cpprestsdk).
 *
 * Allows unit tests to inject a mock callback recorder AND lets Stage 3 swap
 * `CppRestCallbackClient` for a POCO client without changing job orchestration.
 */
class ICallbackClient {
public:
    virtual ~ICallbackClient() = default;

    /**
     * @brief Sends job completion/failure notification to Express.
     * @return true if Express acknowledged with 2xx; false on network/HTTP error (logged, never throws).
     */
    [[nodiscard]] virtual bool notify_job_status(const JobCallbackPayload& payload) noexcept = 0;
};

/**
 * @brief `cpprestsdk` `http_client` implementation delivering JSON callbacks to Express.
 */
class CppRestCallbackClient final : public ICallbackClient {
public:
    CppRestCallbackClient(config::ExpressConfig config, logging::Logger& logger);
    ~CppRestCallbackClient() override = default;

    [[nodiscard]] bool notify_job_status(const JobCallbackPayload& payload) noexcept override;

private:
    config::ExpressConfig config_;
    logging::Logger& logger_;
};

} // namespace log_analyzer::http
