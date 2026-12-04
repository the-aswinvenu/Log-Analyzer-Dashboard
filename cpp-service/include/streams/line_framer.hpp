#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace log_analyzer::streams {

/**
 * @brief Pure C++17 incremental line framer for chunked byte streams.
 *
 * Handles arbitrary chunk boundaries:
 * - Lines split across multiple `feed()` calls.
 * - Both LF (`\n`) and Windows CRLF (`\r\n`).
 * - Final line lacking a trailing newline (`finish()`).
 * - Protection against unbounded memory growth from hostile single lines
 *   without newlines (`max_line_bytes`).
 *
 * Because this class has zero networking dependencies, it belongs to
 * `log_analyzer_domain` and survives the Stage 3 POCO migration unchanged.
 */
class LineFramer {
public:
    struct FramedLine {
        std::uint64_t line_number{0}; // 1-based physical line index
        std::string text;             // Line content without trailing CR/LF
        bool truncated{false};        // True if line exceeded `max_line_bytes`
    };

    using LineCallback = std::function<void(FramedLine)>;

    explicit LineFramer(std::size_t max_line_bytes, LineCallback callback);

    /**
     * @brief Feeds the next raw byte chunk into the framer.
     * Emits each complete line immediately via the registered callback.
     */
    void feed(std::string_view chunk);

    /**
     * @brief Flushes any remaining buffered bytes at EOF as the final line.
     */
    void finish();

    [[nodiscard]] std::uint64_t lines_emitted() const noexcept { return line_number_; }

private:
    void emit_current_line();

    std::size_t max_line_bytes_;
    LineCallback callback_;
    std::string pending_;
    std::uint64_t line_number_{0};
    bool discarding_oversized_line_{false};
};

} // namespace log_analyzer::streams
