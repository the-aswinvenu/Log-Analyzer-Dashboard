#pragma once

#include <atomic>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string_view>

namespace log_analyzer::logging {

enum class LogLevel {
    Debug = 0,
    Info = 1,
    Warn = 2,
    Error = 3,
};

/**
 * @brief Thread-safe, RAII-managed structured logger.
 *
 * Design principles for systems C++:
 * 1. Explicit ownership & lifetime: owned by `Application`, passed by reference (`Logger&`),
 *    avoiding global static-destruction order fiascos.
 * 2. Non-copyable / non-movable (`= delete`): holds a `std::mutex` and `std::ofstream`.
 * 3. Exception-safe (`noexcept`): safe to invoke inside `catch` blocks and destructors.
 */
class Logger {
public:
    explicit Logger(LogLevel min_level = LogLevel::Info);
    Logger(LogLevel min_level, const std::filesystem::path& log_file_path);

    ~Logger() = default;

    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;
    Logger(Logger&&) = delete;
    Logger& operator=(Logger&&) = delete;

    void set_level(LogLevel min_level) noexcept;
    [[nodiscard]] LogLevel level() const noexcept;

    /**
     * @brief Attaches or rotates an output log file in append mode.
     * @return true if the file opened successfully, false otherwise.
     */
    bool set_log_file(const std::filesystem::path& log_file_path) noexcept;

    void log(LogLevel level, std::string_view component, std::string_view message) noexcept;

    void debug(std::string_view component, std::string_view message) noexcept;
    void info(std::string_view component, std::string_view message) noexcept;
    void warn(std::string_view component, std::string_view message) noexcept;
    void error(std::string_view component, std::string_view message) noexcept;

private:
    std::atomic<LogLevel> min_level_;
    std::mutex mutex_;
    std::ofstream file_stream_;
};

} // namespace log_analyzer::logging
