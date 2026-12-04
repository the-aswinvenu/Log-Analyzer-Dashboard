#pragma once

#include "core/security_event.hpp"
#include "core/severity.hpp"

#include <cstdint>
#include <optional>
#include <string>

namespace log_analyzer::core {

/**
 * @brief Structured log timestamp preserving source semantics.
 *
 * `year` and `iso_utc` are populated ONLY when the source log explicitly includes
 * a year (for example ISO-8601). Yearless BSD syslog timestamps leave both as
 * `std::nullopt` (no invented years).
 */
struct LogTimestamp {
    std::optional<int> year;
    std::uint8_t month{1};
    std::uint8_t day{1};
    std::uint8_t hour{0};
    std::uint8_t minute{0};
    std::uint8_t second{0};
    std::optional<std::uint32_t> millisecond;

    std::string raw;                      // Exact timestamp substring from raw line
    std::optional<std::string> iso_utc;   // "YYYY-MM-DDTHH:MM:SSZ" only when year is present
    std::string sort_key;                 // "YYYY-MM-DDTHH:MM:SS" or "--MM-DDTHH:MM:SS"
    std::string hour_bucket;              // "YYYY-MM-DD HH:00" or "--MM-DD HH:00"
};

/**
 * @brief Library-agnostic normalized log record shared across parsers, classifier,
 *        SQLite repositories, REST JSON codecs, and streaming exporters.
 */
struct LogRecord {
    std::int64_t id{0};
    std::string job_id;
    std::uint64_t line_number{0};

    std::string source_format{"unknown"}; // "syslog_bsd", "syslog_iso", or "unknown"
    bool is_malformed{false};
    bool has_explicit_syslog_severity{false};

    std::optional<LogTimestamp> timestamp;
    std::string hostname;
    std::string process_name;
    std::optional<std::int32_t> pid;

    Severity severity{Severity::Unknown};
    SecurityEventType event_type{SecurityEventType::Unrecognized};

    std::optional<std::string> username;
    std::optional<std::string> source_ip;
    std::optional<std::uint16_t> source_port;

    std::string message;
    std::string raw_line;
};

} // namespace log_analyzer::core
