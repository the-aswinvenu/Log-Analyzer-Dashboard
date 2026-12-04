#include "logging/logger.hpp"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>

namespace log_analyzer::logging {

namespace {

[[nodiscard]] std::string_view level_to_string(LogLevel level) noexcept {
    switch (level) {
    case LogLevel::Debug:
        return "DEBUG";
    case LogLevel::Info:
        return "INFO ";
    case LogLevel::Warn:
        return "WARN ";
    case LogLevel::Error:
        return "ERROR";
    }
    return "INFO ";
}

// Formats local wall-clock time safely across threads.
// Note: standard `std::localtime` returns a shared static buffer (race condition + MSVC C4996),
// so we use `localtime_s` on Windows and `localtime_r` on POSIX.
[[nodiscard]] std::string format_timestamp_now() {
    const auto now = std::chrono::system_clock::now();
    const auto ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;
    const std::time_t now_time = std::chrono::system_clock::to_time_t(now);

    std::tm local_tm{};
#ifdef _WIN32
    localtime_s(&local_tm, &now_time);
#else
    localtime_r(&now_time, &local_tm);
#endif

    std::ostringstream oss;
    oss << std::put_time(&local_tm, "%Y-%m-%d %H:%M:%S") << '.' << std::setw(3)
        << std::setfill('0') << ms.count();
    return oss.str();
}

} // namespace

Logger::Logger(LogLevel min_level) : min_level_(min_level) {}

Logger::Logger(LogLevel min_level, const std::filesystem::path& log_file_path)
    : min_level_(min_level) {
    (void)set_log_file(log_file_path);
}

void Logger::set_level(LogLevel min_level) noexcept {
    min_level_.store(min_level, std::memory_order_relaxed);
}

LogLevel Logger::level() const noexcept {
    return min_level_.load(std::memory_order_relaxed);
}

bool Logger::set_log_file(const std::filesystem::path& log_file_path) noexcept {
    try {
        if (log_file_path.has_parent_path()) {
            std::filesystem::create_directories(log_file_path.parent_path());
        }
        std::lock_guard<std::mutex> lock(mutex_);
        file_stream_.close();
        file_stream_.open(log_file_path, std::ios::app);
        return file_stream_.is_open();
    } catch (...) {
        return false;
    }
}

void Logger::log(LogLevel level, std::string_view component, std::string_view message) noexcept {
    if (static_cast<int>(level) < static_cast<int>(min_level_.load(std::memory_order_relaxed))) {
        return;
    }

    try {
        const std::string ts = format_timestamp_now();
        const auto tid = std::this_thread::get_id();

        std::ostringstream line;
        line << '[' << ts << "] [" << level_to_string(level) << "] [tid:" << tid << "] ["
             << component << "] " << message << '\n';
        const std::string formatted = line.str();

        // Single critical section ensures concurrent threads never interleave partial log lines.
        std::lock_guard<std::mutex> lock(mutex_);
        std::clog << formatted;
        std::clog.flush();
        if (file_stream_.is_open()) {
            file_stream_ << formatted;
            file_stream_.flush();
        }
    } catch (...) {
        // Logging must never throw out of destructors or error-recovery paths.
    }
}

void Logger::debug(std::string_view component, std::string_view message) noexcept {
    log(LogLevel::Debug, component, message);
}

void Logger::info(std::string_view component, std::string_view message) noexcept {
    log(LogLevel::Info, component, message);
}

void Logger::warn(std::string_view component, std::string_view message) noexcept {
    log(LogLevel::Warn, component, message);
}

void Logger::error(std::string_view component, std::string_view message) noexcept {
    log(LogLevel::Error, component, message);
}

} // namespace log_analyzer::logging
