#pragma once

#include "core/log_record.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace log_analyzer::core {

enum class ExportFormat {
    Txt,
    Csv,
    Jsonl,
};

[[nodiscard]] std::optional<ExportFormat> parse_export_format(std::string_view raw) noexcept;
[[nodiscard]] std::string_view content_type_for(ExportFormat fmt) noexcept;
[[nodiscard]] std::string_view extension_for(ExportFormat fmt) noexcept;

/**
 * @brief Formats optional format header (for example, CSV column names).
 */
[[nodiscard]] std::string format_export_header(ExportFormat fmt);

/**
 * @brief Formats a single `LogRecord` incrementally for streaming TXT, CSV, or JSONL output.
 */
[[nodiscard]] std::string format_export_record(ExportFormat fmt, const LogRecord& record);

} // namespace log_analyzer::core
