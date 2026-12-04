#include "core/parsers/syslog_bsd_parser.hpp"

#include <array>
#include <charconv>
#include <cstdio>

namespace log_analyzer::core::parsers {

namespace {

[[nodiscard]] bool parse_uint_range(std::string_view sv, int min_v, int max_v, int& out) noexcept {
    if (sv.empty()) {
        return false;
    }
    int val{};
    const auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), val);
    if (ec != std::errc{} || ptr != sv.data() + sv.size()) {
        return false;
    }
    if (val < min_v || val > max_v) {
        return false;
    }
    out = val;
    return true;
}

[[nodiscard]] std::optional<int> parse_month_abbrev(std::string_view mon) noexcept {
    constexpr std::array<std::string_view, 12> kMonths = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    for (std::size_t i = 0; i < kMonths.size(); ++i) {
        if (mon == kMonths[i]) {
            return static_cast<int>(i + 1);
        }
    }
    return std::nullopt;
}

[[nodiscard]] int max_days_for_yearless_month(int month) noexcept {
    // Without a year, Feb 29 is valid (leap year may have produced the log),
    // while Feb 30 or Apr 31 is always invalid.
    constexpr std::array<int, 12> kMaxDays = {31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12) {
        return 0;
    }
    return kMaxDays[static_cast<std::size_t>(month - 1)];
}

[[nodiscard]] bool parse_optional_pri(std::string_view& sv,
                                      std::optional<Severity>& out_sev) noexcept {
    if (sv.empty() || sv.front() != '<') {
        return true;
    }
    const auto close = sv.find('>');
    if (close == std::string_view::npos || close <= 1 || close > 4) {
        return false;
    }
    int pri{};
    if (!parse_uint_range(sv.substr(1, close - 1), 0, 191, pri)) {
        return false;
    }
    out_sev = map_syslog_priority_to_severity(pri);
    sv.remove_prefix(close + 1);
    return true;
}

[[nodiscard]] std::string format_two(int v) {
    char buf[4]{};
    std::snprintf(buf, sizeof(buf), "%02d", v);
    return std::string(buf);
}

} // namespace

std::optional<LogRecord> SyslogBsdParser::parse_line(std::string_view line,
                                                     std::uint64_t line_number) const {
    if (line.empty()) {
        return std::nullopt;
    }

    std::string_view sv = line;
    std::optional<Severity> pri_sev;
    if (!parse_optional_pri(sv, pri_sev)) {
        return std::nullopt;
    }

    // Minimum BSD header: "Dec  4 12:34:56 h p: m" (at least 16 chars for timestamp + space)
    if (sv.size() < 16 || sv[3] != ' ' || sv[6] != ' ' || sv[9] != ':' || sv[12] != ':' ||
        sv[15] != ' ') {
        return std::nullopt;
    }

    const auto month_opt = parse_month_abbrev(sv.substr(0, 3));
    if (!month_opt.has_value()) {
        return std::nullopt;
    }

    std::string_view day_sv = sv.substr(4, 2);
    if (day_sv.front() == ' ') {
        day_sv.remove_prefix(1);
    }

    int day{};
    int hour{};
    int minute{};
    int second{};
    if (!parse_uint_range(day_sv, 1, max_days_for_yearless_month(*month_opt), day) ||
        !parse_uint_range(sv.substr(7, 2), 0, 23, hour) ||
        !parse_uint_range(sv.substr(10, 2), 0, 59, minute) ||
        !parse_uint_range(sv.substr(13, 2), 0, 59, second)) {
        return std::nullopt;
    }

    LogTimestamp ts;
    ts.year = std::nullopt; // Explicitly no invented year
    ts.month = static_cast<std::uint8_t>(*month_opt);
    ts.day = static_cast<std::uint8_t>(day);
    ts.hour = static_cast<std::uint8_t>(hour);
    ts.minute = static_cast<std::uint8_t>(minute);
    ts.second = static_cast<std::uint8_t>(second);
    ts.raw = std::string(sv.substr(0, 15));
    ts.iso_utc = std::nullopt;
    ts.sort_key = "--" + format_two(*month_opt) + "-" + format_two(day) + "T" +
                  format_two(hour) + ":" + format_two(minute) + ":" + format_two(second);
    ts.hour_bucket = "--" + format_two(*month_opt) + "-" + format_two(day) + " " +
                     format_two(hour) + ":00";

    sv.remove_prefix(16);
    while (!sv.empty() && sv.front() == ' ') {
        sv.remove_prefix(1);
    }

    const auto host_end = sv.find(' ');
    if (host_end == std::string_view::npos || host_end == 0) {
        return std::nullopt;
    }
    const std::string_view hostname = sv.substr(0, host_end);
    sv.remove_prefix(host_end + 1);
    while (!sv.empty() && sv.front() == ' ') {
        sv.remove_prefix(1);
    }

    // Process tag ends at ':' (e.g., "sshd[1420]: msg" or "kernel: msg").
    const auto colon = sv.find(':');
    if (colon == std::string_view::npos || colon == 0) {
        return std::nullopt;
    }
    const std::string_view tag = sv.substr(0, colon);
    if (tag.find(' ') != std::string_view::npos) {
        return std::nullopt;
    }

    std::string_view proc = tag;
    std::optional<std::int32_t> pid;
    if (const auto open_br = tag.find('['); open_br != std::string_view::npos) {
        if (tag.back() != ']' || open_br == 0 || open_br + 1 >= tag.size() - 1) {
            return std::nullopt;
        }
        int parsed_pid{};
        if (!parse_uint_range(tag.substr(open_br + 1, tag.size() - open_br - 2), 0, 2147483647,
                              parsed_pid)) {
            return std::nullopt;
        }
        pid = parsed_pid;
        proc = tag.substr(0, open_br);
    }

    sv.remove_prefix(colon + 1);
    if (!sv.empty() && sv.front() == ' ') {
        sv.remove_prefix(1);
    }

    LogRecord rec;
    rec.line_number = line_number;
    rec.source_format = std::string(format_name());
    rec.is_malformed = false;
    rec.has_explicit_syslog_severity = pri_sev.has_value();
    rec.timestamp = std::move(ts);
    rec.hostname = std::string(hostname);
    rec.process_name = std::string(proc);
    rec.pid = pid;
    rec.severity = pri_sev.value_or(Severity::Info);
    rec.event_type = SecurityEventType::Unrecognized;
    rec.message = std::string(sv);
    rec.raw_line = std::string(line);
    return rec;
}

} // namespace log_analyzer::core::parsers
