#pragma once

#include <stdexcept>
#include <string>

namespace log_analyzer::core {

/**
 * @brief Shared error-code taxonomy mapped uniformly to HTTP status codes and JSON error responses.
 *
 * Keeping errors library-agnostic allows domain, database, and job layers to report rich
 * semantic failures without depending on HTTP or networking headers.
 */
enum class ErrorCode {
    InvalidRequest,
    ValidationError,
    InvalidJson,
    NotFound,
    MethodNotAllowed,
    PayloadTooLarge,
    ServiceBusy,
    StorageError,
    ExternalServiceError,
    Cancelled,
    InternalError,
};

[[nodiscard]] inline const char* to_string(ErrorCode code) noexcept {
    switch (code) {
    case ErrorCode::InvalidRequest:
        return "INVALID_REQUEST";
    case ErrorCode::ValidationError:
        return "VALIDATION_ERROR";
    case ErrorCode::InvalidJson:
        return "INVALID_JSON";
    case ErrorCode::NotFound:
        return "NOT_FOUND";
    case ErrorCode::MethodNotAllowed:
        return "METHOD_NOT_ALLOWED";
    case ErrorCode::PayloadTooLarge:
        return "PAYLOAD_TOO_LARGE";
    case ErrorCode::ServiceBusy:
        return "SERVICE_BUSY";
    case ErrorCode::StorageError:
        return "STORAGE_ERROR";
    case ErrorCode::ExternalServiceError:
        return "EXTERNAL_SERVICE_ERROR";
    case ErrorCode::Cancelled:
        return "CANCELLED";
    case ErrorCode::InternalError:
        return "INTERNAL_ERROR";
    }
    return "INTERNAL_ERROR";
}

class ServiceError : public std::runtime_error {
public:
    ServiceError(ErrorCode code, const std::string& message)
        : std::runtime_error(message), code_(code) {}

    [[nodiscard]] ErrorCode code() const noexcept { return code_; }

private:
    ErrorCode code_;
};

} // namespace log_analyzer::core
