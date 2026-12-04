#pragma once

#include "core/parsers/log_parser.hpp"

namespace log_analyzer::core::parsers {

/**
 * @brief Parser for RFC 3164 BSD syslog lines:
 *   [<PRI>]MMM dd HH:MM:SS <hostname> <process>[<pid>]: <message>
 *
 * Preserves the no-invented-years policy: `timestamp.year` and `timestamp.iso_utc`
 * remain `std::nullopt`.
 */
class SyslogBsdParser final : public ILogParser {
public:
    [[nodiscard]] std::string_view format_name() const noexcept override { return "syslog_bsd"; }

    [[nodiscard]] std::optional<LogRecord> parse_line(
        std::string_view line,
        std::uint64_t line_number) const override;
};

} // namespace log_analyzer::core::parsers
