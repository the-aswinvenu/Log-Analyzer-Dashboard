#pragma once

#include "core/parsers/log_parser.hpp"

namespace log_analyzer::core::parsers {

/**
 * @brief Parser for ISO-8601 / RFC 5424 style syslog lines:
 *   [<PRI>][1 ]YYYY-MM-DDTHH:MM:SS(.frac)?(Z|[+-]HH:MM) <hostname> <process>[<pid>]: <message>
 */
class SyslogIsoParser final : public ILogParser {
public:
    [[nodiscard]] std::string_view format_name() const noexcept override { return "syslog_iso"; }

    [[nodiscard]] std::optional<LogRecord> parse_line(
        std::string_view line,
        std::uint64_t line_number) const override;
};

} // namespace log_analyzer::core::parsers
