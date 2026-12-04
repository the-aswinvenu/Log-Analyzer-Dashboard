#pragma once

#include "config/config.hpp"
#include "database/job_repository.hpp"
#include "database/log_repository.hpp"
#include "database/statistics_repository.hpp"
#include "http/http_server.hpp"
#include "jobs/job_executor.hpp"
#include "jobs/job_service.hpp"
#include "streams/export_streamer.hpp"

#include <chrono>
#include <memory>

namespace log_analyzer::http {

/**
 * @brief Registers all Module 17 & 19 REST endpoints onto `HttpServer` and translates
 *        domain/database DTOs into the unified JSON response envelope.
 */
class ApiHandlers {
public:
    ApiHandlers(config::AppConfig config,
                std::chrono::steady_clock::time_point started_at,
                std::shared_ptr<jobs::JobExecutor> executor,
                std::shared_ptr<jobs::JobService> job_service,
                std::shared_ptr<database::SqliteLogRepository> log_repo,
                std::shared_ptr<database::SqliteStatisticsRepository> stats_repo,
                std::shared_ptr<streams::ExportStreamer> export_streamer);

    void register_all(HttpServer& server) const;

    [[nodiscard]] static database::LogQueryFilter parse_log_filter(
        const HttpRequestContext& ctx,
        bool require_search_query = false);

private:
    config::AppConfig config_;
    std::chrono::steady_clock::time_point started_at_;
    std::shared_ptr<jobs::JobExecutor> executor_;
    std::shared_ptr<jobs::JobService> job_service_;
    std::shared_ptr<database::SqliteLogRepository> log_repo_;
    std::shared_ptr<database::SqliteStatisticsRepository> stats_repo_;
    std::shared_ptr<streams::ExportStreamer> export_streamer_;
};

} // namespace log_analyzer::http
