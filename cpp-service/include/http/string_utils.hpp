#pragma once

#include <cpprest/asyncrt_utils.h>

#include <string>
#include <string_view>
#include <unordered_map>

namespace log_analyzer::http {

/**
 * @brief Converts internal UTF-8 `std::string_view` to `cpprestsdk`'s `utility::string_t`.
 *
 * LEARNING NOTE (cpprestsdk String Boundary):
 * On Windows, `cpprestsdk` defines `utility::string_t` as `std::wstring` (UTF-16),
 * whereas on Linux/macOS it is `std::string` (UTF-8). Keeping our core domain,
 * parsers, and SQLite strictly in UTF-8 `std::string` and converting ONLY at the
 * `http/` boundary prevents `wchar_t` leakage across the codebase and keeps the
 * future POCO migration straightforward.
 */
[[nodiscard]] utility::string_t to_utility_string(std::string_view utf8);

/**
 * @brief Converts `cpprestsdk`'s `utility::string_t` back to UTF-8 `std::string`.
 */
[[nodiscard]] std::string to_utf8(const utility::string_t& native_str);

/**
 * @brief Replaces malformed UTF-8 byte sequences with U+FFFD (EF BF BD).
 *
 * `utility::conversions::to_string_t` / `web::json` can throw on invalid UTF-8 bytes
 * (for example, raw binary bytes inside malformed log lines). Sanitizing untrusted
 * input before JSON serialization or UTF-16 conversion prevents crashes.
 */
[[nodiscard]] std::string sanitize_utf8(std::string_view input);

/**
 * @brief Percent-decodes a URL component (`%XX`, optionally treating `+` as space).
 */
[[nodiscard]] std::string url_decode(std::string_view encoded, bool plus_as_space = false);

/**
 * @brief Parses a raw URL query string (without leading '?') into decoded key-value pairs.
 */
[[nodiscard]] std::unordered_map<std::string, std::string> parse_query_string(
    std::string_view raw_query);

/**
 * @brief ASCII-lowercases a string (used for HTTP header names).
 */
[[nodiscard]] std::string to_lower_ascii(std::string_view input);

} // namespace log_analyzer::http
