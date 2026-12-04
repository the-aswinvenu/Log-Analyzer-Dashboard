#pragma once

#include "core/log_record.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace log_analyzer::core::parsers {

/**
 * @brief Interface implemented by format-specific log envelope parsers.
 *
 * Parsers avoid `std::regex` in hot loops and rely on zero-copy `std::string_view`
 * scanning + `std::from_chars` so malformed lines never throw or backtrack exponentially.
 */
class ILogParser {
public:
    virtual ~ILogParser() = default;

    [[nodiscard]] virtual std::string_view format_name() const noexcept = 0;
    [[nodiscard]] virtual std::optional<LogRecord> parse_line(
        std::string_view line,
        std::uint64_t line_number) const = 0;
};

/**
 * @brief Dispatches raw log lines across registered parsers and falls back safely
 *        to a structured malformed `LogRecord` preserving `raw_line`.
 */
class ParserDispatcher {
public:
    ParserDispatcher();

    [[nodiscard]] LogRecord parse(std::string_view raw_line,
                                  std::uint64_t line_number,
                                  const std::string& job_id = "") const;

private:
    std::vector<std::unique_ptr<ILogParser>> parsers_;
};

} // namespace log_analyzer::core::parsers
