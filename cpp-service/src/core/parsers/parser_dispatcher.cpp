#include "core/parsers/log_parser.hpp"
#include "core/parsers/syslog_bsd_parser.hpp"
#include "core/parsers/syslog_iso_parser.hpp"

#include <cstdint>

namespace log_analyzer::core::parsers {

namespace {

[[nodiscard]] std::string sanitize_utf8_copy(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    std::size_t i = 0;
    const std::size_t n = input.size();
    while (i < n) {
        const auto b0 = static_cast<std::uint8_t>(input[i]);
        if (b0 <= 0x7F) {
            out.push_back(static_cast<char>(b0));
            ++i;
        } else if (b0 >= 0xC2 && b0 <= 0xDF && i + 1 < n &&
                   (static_cast<std::uint8_t>(input[i + 1]) & 0xC0) == 0x80) {
            out.append(input.substr(i, 2));
            i += 2;
        } else if (b0 >= 0xE0 && b0 <= 0xEF && i + 2 < n &&
                   (static_cast<std::uint8_t>(input[i + 1]) & 0xC0) == 0x80 &&
                   (static_cast<std::uint8_t>(input[i + 2]) & 0xC0) == 0x80) {
            out.append(input.substr(i, 3));
            i += 3;
        } else if (b0 >= 0xF0 && b0 <= 0xF4 && i + 3 < n &&
                   (static_cast<std::uint8_t>(input[i + 1]) & 0xC0) == 0x80 &&
                   (static_cast<std::uint8_t>(input[i + 2]) & 0xC0) == 0x80 &&
                   (static_cast<std::uint8_t>(input[i + 3]) & 0xC0) == 0x80) {
            out.append(input.substr(i, 4));
            i += 4;
        } else {
            out.append("\xEF\xBF\xBD");
            ++i;
        }
    }
    return out;
}

} // namespace

ParserDispatcher::ParserDispatcher() {
    parsers_.push_back(std::make_unique<SyslogIsoParser>());
    parsers_.push_back(std::make_unique<SyslogBsdParser>());
}

LogRecord ParserDispatcher::parse(std::string_view raw_line,
                                  std::uint64_t line_number,
                                  const std::string& job_id) const {
    const std::string clean_raw = sanitize_utf8_copy(raw_line);
    for (const auto& parser : parsers_) {
        if (auto parsed = parser->parse_line(clean_raw, line_number)) {
            parsed->job_id = job_id;
            return *parsed;
        }
    }

    LogRecord malformed;
    malformed.job_id = job_id;
    malformed.line_number = line_number;
    malformed.source_format = "unknown";
    malformed.is_malformed = true;
    malformed.severity = Severity::Unknown;
    malformed.event_type = SecurityEventType::Malformed;
    malformed.message = clean_raw;
    malformed.raw_line = clean_raw;
    return malformed;
}

} // namespace log_analyzer::core::parsers
