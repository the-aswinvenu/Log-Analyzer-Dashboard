#pragma once

#include "config/config.hpp"
#include "database/job_repository.hpp"
#include "database/log_repository.hpp"
#include "database/sqlite_connection.hpp"
#include "database/statistics_repository.hpp"
#include "http/api_handlers.hpp"
#include "http/callback_client.hpp"
#include "http/http_server.hpp"
#include "jobs/job_executor.hpp"
#include "jobs/log_pipeline.hpp"
#include "jobs/job_service.hpp"
#include "logging/logger.hpp"
#include "streams/export_streamer.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <memory>
#include <mutex>

namespace log_analyzer::app {

/**
 * @brief Top-level lifecycle controller for the C++ Log Analyzer Service.
 *
 * Member declaration order guarantees reverse-construction teardown:
 *   logger_ -> config_ -> database_ -> repositories -> pipeline/executor/service -> http_server_
 */
class Application {
public:
    explicit Application(std::filesystem::path config_path,
                         logging::LogLevel log_level = logging::LogLevel::Info);
    ~Application();

    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;
    Application(Application&&) = delete;
    Application& operator=(Application&&) = delete;

    void initialize();
    [[nodiscard]] int run();
    void request_shutdown() noexcept;
    void shutdown() noexcept;

    [[nodiscard]] const config::AppConfig& config() const noexcept { return config_; }
    [[nodiscard]] logging::Logger& logger() noexcept { return logger_; }

private:
    std::filesystem::path config_path_;
    logging::Logger logger_;
    config::AppConfig config_{};
    std::chrono::steady_clock::time_point started_at_{};

    std::shared_ptr<database::SqliteDatabase> database_;
    std::shared_ptr<database::SqliteJobRepository> job_repo_;
    std::shared_ptr<database::SqliteLogRepository> log_repo_;
    std::shared_ptr<database::SqliteStatisticsRepository> stats_repo_;

    std::shared_ptr<http::ICallbackClient> callback_client_;
    std::shared_ptr<jobs::JobExecutor> job_executor_;
    std::shared_ptr<jobs::LogPipeline> log_pipeline_;
    std::shared_ptr<jobs::JobService> job_service_;
    std::shared_ptr<streams::ExportStreamer> export_streamer_;
    std::unique_ptr<http::ApiHandlers> api_handlers_;
    std::unique_ptr<http::HttpServer> http_server_;

    std::atomic<bool> initialized_{false};
    std::atomic<bool> shutdown_requested_{false};
    std::atomic<bool> shut_down_{false};
    std::mutex wait_mutex_;
    std::condition_variable wait_cv_;
};

} // namespace log_analyzer::app
