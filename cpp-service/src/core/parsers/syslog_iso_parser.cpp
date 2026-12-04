#include "core/parsers/syslog_iso_parser.hpp"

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

[[nodiscard]] bool is_leap_year(int y) noexcept {
    return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

[[nodiscard]] int days_in_month(int y, int m) noexcept {
    switch (m) {
    case 1:
    case 3:
    case 5:
    case 7:
    case 8:
    case 10:
    case 12:
        return 31;
    case 4:
    case 6:
    case 9:
    case 11:
        return 30;
    case 2:
        return is_leap_year(y) ? 29 : 28;
    default:
        return 0;
    }
}

// Howard Hinnant's civil-date <-> days-since-epoch algorithms: exact, branch-light,
// and completely free of local timezone side effects.
[[nodiscard]] std::int64_t days_from_civil(std::int64_t y, unsigned m, unsigned d) noexcept {
    y -= m <= 2;
    const std::int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<std::int64_t>(doe) - 719468;
}

void civil_from_days(std::int64_t z, int& out_y, unsigned& out_m, unsigned& out_d) noexcept {
    z += 719468;
    const std::int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const std::int64_t y = static_cast<std::int64_t>(yoe) + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    out_d = doy - (153 * mp + 2) / 5 + 1;
    out_m = mp + (mp < 10 ? 3 : -9);
    out_y = static_cast<int>(y + (out_m <= 2));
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

} // namespace

std::optional<LogRecord> SyslogIsoParser::parse_line(std::string_view line,
                                                     std::uint64_t line_number) const {
    if (line.empty()) {
        return std::nullopt;
    }

    std::string_view sv = line;
    std::optional<Severity> pri_sev;
    if (!parse_optional_pri(sv, pri_sev)) {
        return std::nullopt;
    }

    // Optional RFC 5424 version prefix ("1 ") immediately after <PRI>.
    if (pri_sev.has_value() && sv.size() >= 2 && sv[0] == '1' && sv[1] == ' ') {
        sv.remove_prefix(2);
    }

    const auto ts_end = sv.find(' ');
    if (ts_end == std::string_view::npos || ts_end < 20) {
        return std::nullopt;
    }
    const std::string_view ts_sv = sv.substr(0, ts_end);
    if (ts_sv[4] != '-' || ts_sv[7] != '-' || (ts_sv[10] != 'T' && ts_sv[10] != 't') ||
        ts_sv[13] != ':' || ts_sv[16] != ':') {
        return std::nullopt;
    }

    int year{};
    int month{};
    int day{};
    int hour{};
    int minute{};
    int second{};
    if (!parse_uint_range(ts_sv.substr(0, 4), 1970, 2999, year) ||
        !parse_uint_range(ts_sv.substr(5, 2), 1, 12, month) ||
        !parse_uint_range(ts_sv.substr(8, 2), 1, days_in_month(year, month), day) ||
        !parse_uint_range(ts_sv.substr(11, 2), 0, 23, hour) ||
        !parse_uint_range(ts_sv.substr(14, 2), 0, 59, minute) ||
        !parse_uint_range(ts_sv.substr(17, 2), 0, 59, second)) {
        return std::nullopt;
    }

    std::size_t idx = 19;
    std::optional<std::uint32_t> millis;
    if (idx < ts_sv.size() && (ts_sv[idx] == '.' || ts_sv[idx] == ',')) {
        ++idx;
        const std::size_t frac_start = idx;
        while (idx < ts_sv.size() && ts_sv[idx] >= '0' && ts_sv[idx] <= '9') {
            ++idx;
        }
        if (idx == frac_start) {
            return std::nullopt;
        }
        int frac_ms = 0;
        const std::size_t digits = std::min<std::size_t>(3, idx - frac_start);
        if (!parse_uint_range(ts_sv.substr(frac_start, digits), 0, 999, frac_ms)) {
            return std::nullopt;
        }
        if (digits == 1) {
            frac_ms *= 100;
        } else if (digits == 2) {
            frac_ms *= 10;
        }
        millis = static_cast<std::uint32_t>(frac_ms);
    }

    int tz_offset_seconds = 0;
    if (idx < ts_sv.size()) {
        if (ts_sv[idx] == 'Z' || ts_sv[idx] == 'z') {
            if (idx + 1 != ts_sv.size()) {
                return std::nullopt;
            }
        } else if (ts_sv[idx] == '+' || ts_sv[idx] == '-') {
            const int sign = (ts_sv[idx] == '+') ? 1 : -1;
            const std::string_view off = ts_sv.substr(idx + 1);
            int off_h{};
            int off_m{};
            if (off.size() == 5 && off[2] == ':') {
                if (!parse_uint_range(off.substr(0, 2), 0, 23, off_h) ||
                    !parse_uint_range(off.substr(3, 2), 0, 59, off_m)) {
                    return std::nullopt;
                }
            } else if (off.size() == 4) {
                if (!parse_uint_range(off.substr(0, 2), 0, 23, off_h) ||
                    !parse_uint_range(off.substr(2, 2), 0, 59, off_m)) {
                    return std::nullopt;
                }
            } else {
                return std::nullopt;
            }
            tz_offset_seconds = sign * (off_h * 3600 + off_m * 60);
        } else {
            return std::nullopt;
        }
    }

    // Normalize explicit timezone offsets to UTC.
    const std::int64_t days = days_from_civil(year, static_cast<unsigned>(month),
                                              static_cast<unsigned>(day));
    const std::int64_t total_sec = days * 86400 + hour * 3600 + minute * 60 + second -
                                   tz_offset_seconds;
    std::int64_t utc_days = total_sec / 86400;
    std::int64_t rem_sec = total_sec % 86400;
    if (rem_sec < 0) {
        rem_sec += 86400;
        --utc_days;
    }

    int utc_y{};
    unsigned utc_m{};
    unsigned utc_d{};
    civil_from_days(utc_days, utc_y, utc_m, utc_d);
    const int utc_h = static_cast<int>(rem_sec / 3600);
    const int utc_min = static_cast<int>((rem_sec % 3600) / 60);
    const int utc_s = static_cast<int>(rem_sec % 60);

    char iso_buf[32]{};
    std::snprintf(iso_buf, sizeof(iso_buf), "%04d-%02u-%02uT%02d:%02d:%02dZ", utc_y, utc_m, utc_d,
                  utc_h, utc_min, utc_s);
    char sort_buf[32]{};
    std::snprintf(sort_buf, sizeof(sort_buf), "%04d-%02u-%02uT%02d:%02d:%02d", utc_y, utc_m, utc_d,
                  utc_h, utc_min, utc_s);
    char bucket_buf[32]{};
    std::snprintf(bucket_buf, sizeof(bucket_buf), "%04d-%02u-%02u %02d:00", utc_y, utc_m, utc_d,
                  utc_h);

    LogTimestamp ts;
    ts.year = utc_y;
    ts.month = static_cast<std::uint8_t>(utc_m);
    ts.day = static_cast<std::uint8_t>(utc_d);
    ts.hour = static_cast<std::uint8_t>(utc_h);
    ts.minute = static_cast<std::uint8_t>(utc_min);
    ts.second = static_cast<std::uint8_t>(utc_s);
    ts.millisecond = millis;
    ts.raw = std::string(ts_sv);
    ts.iso_utc = std::string(iso_buf);
    ts.sort_key = std::string(sort_buf);
    ts.hour_bucket = std::string(bucket_buf);

    sv.remove_prefix(ts_end + 1);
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
