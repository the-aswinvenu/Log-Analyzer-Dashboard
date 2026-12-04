#pragma once

#include "core/service_error.hpp"
#include "http/http_types.hpp"

#include <cpprest/json.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace log_analyzer::http {

inline constexpr std::size_t kMaxControlJsonBodyBytes = 1024 * 1024; // 1 MiB safety cap

/**
 * @brief Maps domain `ErrorCode` values to canonical HTTP status codes.
 */
[[nodiscard]] std::uint16_t status_for_error(core::ErrorCode code) noexcept;

/**
 * @brief Builds a `web::json::value` UTF-8 string cleanly at the cpprestsdk boundary.
 */
[[nodiscard]] web::json::value json_string(std::string_view utf8);

/**
 * @brief Parses a raw UTF-8 request body into a JSON object.
 * @throws core::ServiceError (InvalidJson / PayloadTooLarge) on oversized, malformed,
 *         empty, or non-object JSON payloads.
 */
[[nodiscard]] web::json::value parse_json_object(std::string_view body);

[[nodiscard]] std::string require_non_empty_string(const web::json::value& obj,
                                                   std::string_view field);

[[nodiscard]] std::optional<std::string> optional_string(const web::json::value& obj,
                                                         std::string_view field);

[[nodiscard]] std::uint64_t require_uint64(const web::json::value& obj, std::string_view field);

[[nodiscard]] std::optional<std::uint64_t> optional_uint64(const web::json::value& obj,
                                                           std::string_view field);

/**
 * @brief Serializes a unified success response:
 *   { "success": true, "data": ..., "meta": ... (optional) }
 */
[[nodiscard]] HttpResponseData make_success_response(
    std::uint16_t status_code,
    const web::json::value& data,
    std::optional<web::json::value> meta = std::nullopt);

/**
 * @brief Serializes a unified error response:
 *   { "success": false, "error": { "code": "...", "message": "..." } }
 */
[[nodiscard]] HttpResponseData make_error_response(std::uint16_t status_code,
                                                   core::ErrorCode code,
                                                   std::string_view message);

[[nodiscard]] HttpResponseData make_error_response(core::ErrorCode code,
                                                   std::string_view message);

} // namespace log_analyzer::http
