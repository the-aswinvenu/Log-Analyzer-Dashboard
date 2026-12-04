#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace log_analyzer::core {

enum class Severity {
    Debug,
    Info,
    Notice,
    Warn,
    Error,
    Critical,
    Unknown,
};

[[nodiscard]] std::string_view to_string(Severity severity) noexcept;
[[nodiscard]] std::optional<Severity> parse_severity(std::string_view raw) noexcept;
[[nodiscard]] Severity map_syslog_priority_to_severity(int priority_level) noexcept;

} // namespace log_analyzer::core
