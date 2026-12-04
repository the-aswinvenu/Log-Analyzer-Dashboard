#include "http/api_handlers.hpp"
#include "core/export_formatter.hpp"
#include "core/security_event.hpp"
#include "core/service_error.hpp"
#include "core/severity.hpp"
#include "http/json_codec.hpp"
#include "http/string_utils.hpp"

#include <cpprest/json.h>

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <utility>

namespace log_analyzer::http {

namespace {

[[nodiscard]] std::size_t parse_size_param(const std::optional<std::string>& raw,
                                           std::string_view name,
                                           std::size_t default_val,
                                           std::size_t min_val,
                                           std::size_t max_val) {
    if (!raw.has_value() || raw->empty()) {
        return default_val;
    }
    std::size_t val{};
    const auto [ptr, ec] = std::from_chars(raw->data(), raw->data() + raw->size(), val);
    if (ec != std::errc{} || ptr != raw->data() + raw->size()) {
        throw core::ServiceError(core::ErrorCode::ValidationError,
                                 "Query parameter '" + std::string(name) +
                                     "' must be a non-negative integer");
    }
    if (val < min_val || val > max_val) {
        throw core::ServiceError(core::ErrorCode::ValidationError,
                                 "Query parameter '" + std::string(name) + "' must be between " +
                                     std::to_string(min_val) + " and " + std::to_string(max_val));
    }
    return val;
}

[[nodiscard]] std::int64_t parse_positive_int64(std::string_view raw, std::string_view name) {
    if (raw.empty()) {
        throw core::ServiceError(core::ErrorCode::ValidationError,
                                 "Missing required parameter '" + std::string(name) + "'");
    }
    std::int64_t val{};
    const auto [ptr, ec] = std::from_chars(raw.data(), raw.data() + raw.size(), val);
    if (ec != std::errc{} || ptr != raw.data() + raw.size() || val <= 0) {
        throw core::ServiceError(core::ErrorCode::ValidationError,
                                 "Parameter '" + std::string(name) +
                                     "' must be a positive integer");
    }
    return val;
}

[[nodiscard]] web::json::value job_to_json(const jobs::JobRecord& job) {
    web::json::value obj = web::json::value::object();
    obj[to_utility_string("jobId")] = json_string(job.job_id);
    obj[to_utility_string("uploadId")] = json_string(job.upload_id);
    obj[to_utility_string("originalFilename")] = json_string(job.original_filename);
    obj[to_utility_string("fileSizeBytes")] = web::json::value::number(job.file_size_bytes);
    obj[to_utility_string("status")] = json_string(jobs::to_string(job.status));
    obj[to_utility_string("totalLines")] = web::json::value::number(job.counts.total_lines);
    obj[to_utility_string("parsedLines")] = web::json::value::number(job.counts.parsed_lines);
    obj[to_utility_string("malformedLines")] = web::json::value::number(job.counts.malformed_lines);
    obj[to_utility_string("unrecognizedLines")] =
        web::json::value::number(job.counts.unrecognized_lines);
    obj[to_utility_string("errorMessage")] =
        job.error_message.has_value() ? json_string(*job.error_message) : web::json::value::null();
    obj[to_utility_string("createdAt")] = json_string(job.created_at);
    obj[to_utility_string("startedAt")] =
        job.started_at.has_value() ? json_string(*job.started_at) : web::json::value::null();
    obj[to_utility_string("completedAt")] =
        job.completed_at.has_value() ? json_string(*job.completed_at) : web::json::value::null();
    return obj;
}

[[nodiscard]] web::json::value log_to_json(const core::LogRecord& rec) {
    web::json::value obj = web::json::value::object();
    obj[to_utility_string("id")] = web::json::value::number(rec.id);
    obj[to_utility_string("jobId")] = json_string(rec.job_id);
    obj[to_utility_string("lineNumber")] = web::json::value::number(rec.line_number);
    obj[to_utility_string("sourceFormat")] = json_string(rec.source_format);
    obj[to_utility_string("isMalformed")] = web::json::value::boolean(rec.is_malformed);

    if (rec.timestamp.has_value()) {
        obj[to_utility_string("timestampRaw")] = json_string(rec.timestamp->raw);
        obj[to_utility_string("timestampIso")] = rec.timestamp->iso_utc.has_value()
                                                     ? json_string(*rec.timestamp->iso_utc)
                                                     : web::json::value::null();
        obj[to_utility_string("timestampSort")] = json_string(rec.timestamp->sort_key);
    } else {
        obj[to_utility_string("timestampRaw")] = web::json::value::null();
        obj[to_utility_string("timestampIso")] = web::json::value::null();
        obj[to_utility_string("timestampSort")] = web::json::value::null();
    }

    obj[to_utility_string("hostname")] = json_string(rec.hostname);
    obj[to_utility_string("processName")] = json_string(rec.process_name);
    obj[to_utility_string("pid")] =
        rec.pid.has_value() ? web::json::value::number(*rec.pid) : web::json::value::null();
    obj[to_utility_string("severity")] = json_string(core::to_string(rec.severity));
    obj[to_utility_string("eventType")] = json_string(core::to_string(rec.event_type));
    obj[to_utility_string("username")] =
        rec.username.has_value() ? json_string(*rec.username) : web::json::value::null();
    obj[to_utility_string("sourceIp")] =
        rec.source_ip.has_value() ? json_string(*rec.source_ip) : web::json::value::null();
    obj[to_utility_string("sourcePort")] = rec.source_port.has_value()
                                               ? web::json::value::number(*rec.source_port)
                                               : web::json::value::null();
    obj[to_utility_string("message")] = json_string(rec.message);
    obj[to_utility_string("rawLine")] = json_string(rec.raw_line);
    return obj;
}

[[nodiscard]] web::json::value buckets_to_json(const std::vector<core::CountBucket>& buckets) {
    web::json::value arr = web::json::value::array(buckets.size());
    for (std::size_t i = 0; i < buckets.size(); ++i) {
        web::json::value item = web::json::value::object();
        item[to_utility_string("key")] = json_string(buckets[i].key);
        item[to_utility_string("count")] = web::json::value::number(buckets[i].count);
        arr[i] = std::move(item);
    }
    return arr;
}

[[nodiscard]] web::json::value stats_to_json(const core::LogStatistics& stats) {
    web::json::value data = web::json::value::object();
    data[to_utility_string("totalJobs")] = web::json::value::number(stats.total_jobs);
    data[to_utility_string("completedJobs")] = web::json::value::number(stats.completed_jobs);
    data[to_utility_string("failedJobs")] = web::json::value::number(stats.failed_jobs);
    data[to_utility_string("totalRecords")] = web::json::value::number(stats.total_records);
    data[to_utility_string("parsedRecords")] = web::json::value::number(stats.parsed_records);
    data[to_utility_string("malformedRecords")] = web::json::value::number(stats.malformed_records);
    data[to_utility_string("unrecognizedRecords")] =
        web::json::value::number(stats.unrecognized_records);

    data[to_utility_string("severityDistribution")] = buckets_to_json(stats.severity_distribution);
    data[to_utility_string("eventDistribution")] = buckets_to_json(stats.event_distribution);
    data[to_utility_string("topProcesses")] = buckets_to_json(stats.top_processes);
    data[to_utility_string("topHosts")] = buckets_to_json(stats.top_hosts);

    web::json::value auth = web::json::value::object();
    auth[to_utility_string("sshSuccessCount")] =
        web::json::value::number(stats.auth_summary.ssh_success_count);
    auth[to_utility_string("sshFailureCount")] =
        web::json::value::number(stats.auth_summary.ssh_failure_count);
    auth[to_utility_string("sshInvalidUserCount")] =
        web::json::value::number(stats.auth_summary.ssh_invalid_user_count);
    auth[to_utility_string("sshRepeatedFailureCount")] =
        web::json::value::number(stats.auth_summary.ssh_repeated_failure_count);
    auth[to_utility_string("sudoCommandCount")] =
        web::json::value::number(stats.auth_summary.sudo_command_count);
    auth[to_utility_string("sudoFailureCount")] =
        web::json::value::number(stats.auth_summary.sudo_failure_count);
    auth[to_utility_string("topOffendingIps")] =
        buckets_to_json(stats.auth_summary.top_offending_ips);
    auth[to_utility_string("topTargetedUsers")] =
        buckets_to_json(stats.auth_summary.top_targeted_users);
    data[to_utility_string("authSummary")] = std::move(auth);

    web::json::value timeline = web::json::value::array(stats.timeline.size());
    for (std::size_t i = 0; i < stats.timeline.size(); ++i) {
        web::json::value item = web::json::value::object();
        item[to_utility_string("hourBucket")] = json_string(stats.timeline[i].hour_bucket);
        item[to_utility_string("severity")] = json_string(stats.timeline[i].severity);
        item[to_utility_string("count")] = web::json::value::number(stats.timeline[i].count);
        timeline[i] = std::move(item);
    }
    data[to_utility_string("timeline")] = std::move(timeline);
    return data;
}

[[nodiscard]] HttpResponseData build_logs_response(const database::LogQueryResult& res) {
    web::json::value items = web::json::value::array(res.items.size());
    for (std::size_t i = 0; i < res.items.size(); ++i) {
        items[i] = log_to_json(res.items[i]);
    }
    web::json::value meta = web::json::value::object();
    meta[to_utility_string("total")] = web::json::value::number(res.total_count);
    meta[to_utility_string("page")] = web::json::value::number(res.page);
    meta[to_utility_string("limit")] = web::json::value::number(res.limit);
    const std::uint64_t total_pages =
        res.limit > 0 ? ((res.total_count + res.limit - 1) / res.limit) : 0;
    meta[to_utility_string("totalPages")] = web::json::value::number(total_pages);
    return make_success_response(200, items, meta);
}

} // namespace

ApiHandlers::ApiHandlers(config::AppConfig config,
                         std::chrono::steady_clock::time_point started_at,
                         std::shared_ptr<jobs::JobExecutor> executor,
                         std::shared_ptr<jobs::JobService> job_service,
                         std::shared_ptr<database::SqliteLogRepository> log_repo,
                         std::shared_ptr<database::SqliteStatisticsRepository> stats_repo,
                         std::shared_ptr<streams::ExportStreamer> export_streamer)
    : config_(std::move(config)),
      started_at_(started_at),
      executor_(std::move(executor)),
      job_service_(std::move(job_service)),
      log_repo_(std::move(log_repo)),
      stats_repo_(std::move(stats_repo)),
      export_streamer_(std::move(export_streamer)) {}

database::LogQueryFilter ApiHandlers::parse_log_filter(const HttpRequestContext& ctx,
                                                       bool require_search_query) {
    database::LogQueryFilter filter;
    filter.job_id = ctx.query_param("jobId");
    filter.process_name = ctx.query_param("process");
    filter.hostname = ctx.query_param("host");
    filter.source_ip = ctx.query_param("sourceIp");
    filter.username = ctx.query_param("username");
    filter.from = ctx.query_param("from");
    filter.to = ctx.query_param("to");
    filter.search = ctx.query_param("q");

    if (require_search_query && (!filter.search.has_value() || filter.search->empty())) {
        throw core::ServiceError(core::ErrorCode::ValidationError,
                                 "Query parameter 'q' is required for /logs/search");
    }

    if (const auto sev = ctx.query_param("severity"); sev.has_value() && !sev->empty()) {
        filter.severity = core::parse_severity(*sev);
        if (!filter.severity.has_value()) {
            throw core::ServiceError(core::ErrorCode::ValidationError,
                                     "Invalid severity level: " + *sev);
        }
    }

    if (const auto evt = ctx.query_param("eventType"); evt.has_value() && !evt->empty()) {
        filter.event_type = core::parse_security_event(*evt);
        if (!filter.event_type.has_value()) {
            throw core::ServiceError(core::ErrorCode::ValidationError,
                                     "Invalid eventType: " + *evt);
        }
    }

    if (const auto mal = ctx.query_param("includeMalformed"); mal.has_value() && !mal->empty()) {
        if (*mal == "true" || *mal == "1") {
            filter.include_malformed = true;
        } else if (*mal == "false" || *mal == "0") {
            filter.include_malformed = false;
        } else {
            throw core::ServiceError(core::ErrorCode::ValidationError,
                                     "Invalid boolean for 'includeMalformed'");
        }
    }

    if (const auto sort_by = ctx.query_param("sortBy"); sort_by.has_value() && !sort_by->empty()) {
        filter.sort_by = *sort_by;
    }
    if (const auto sort_ord = ctx.query_param("sortOrder");
        sort_ord.has_value() && !sort_ord->empty()) {
        filter.sort_order = *sort_ord;
    }

    filter.page = parse_size_param(ctx.query_param("page"), "page", 1, 1, 1000000);
    filter.limit = parse_size_param(ctx.query_param("limit"), "limit", 50, 1, 500);
    return filter;
}

void ApiHandlers::register_all(HttpServer& server) const {
    server.add_route(HttpMethod::Get, "/health", [](const HttpRequestContext&) {
        web::json::value data = web::json::value::object();
        data[to_utility_string("status")] = json_string("ok");
        data[to_utility_string("service")] = json_string("log-analyzer-cpp");
        data[to_utility_string("backend")] = json_string("cpprestsdk");
        return make_success_response(200, data);
    });

    server.add_route(HttpMethod::Get, "/api/v1/status", [this](const HttpRequestContext&) {
        const auto uptime_sec = std::chrono::duration_cast<std::chrono::seconds>(
                                    std::chrono::steady_clock::now() - started_at_)
                                    .count();
        web::json::value data = web::json::value::object();
        data[to_utility_string("status")] = json_string("running");
        data[to_utility_string("uptimeSeconds")] =
            web::json::value::number(static_cast<std::int64_t>(uptime_sec));
        data[to_utility_string("activeJobs")] =
            web::json::value::number(executor_->active_count());
        data[to_utility_string("queuedJobs")] =
            web::json::value::number(executor_->queued_count());
        data[to_utility_string("maxConcurrentJobs")] =
            web::json::value::number(config_.processing.maximum_concurrent_jobs);
        data[to_utility_string("maxFileSizeBytes")] =
            web::json::value::number(config_.processing.maximum_file_size);
        data[to_utility_string("readBufferBytes")] =
            web::json::value::number(config_.processing.read_buffer_size);
        return make_success_response(200, data);
    });

    server.add_route(HttpMethod::Post, "/api/v1/jobs", [this](const HttpRequestContext& req) {
        const web::json::value body = parse_json_object(req.body);
        jobs::JobSubmissionRequest sub;
        sub.job_id = require_non_empty_string(body, "jobId");
        sub.upload_id = require_non_empty_string(body, "uploadId");
        sub.original_filename = require_non_empty_string(body, "originalFilename");

        const jobs::JobRecord created = job_service_->submit_job(sub);
        return make_success_response(202, job_to_json(created));
    });

    server.add_route(HttpMethod::Get, "/api/v1/jobs", [this](const HttpRequestContext& req) {
        const std::size_t limit = parse_size_param(req.query_param("limit"), "limit", 50, 1, 200);
        const std::size_t offset =
            parse_size_param(req.query_param("offset"), "offset", 0, 0, 1000000);

        std::optional<jobs::JobStatus> status_filter;
        if (const auto raw_status = req.query_param("status");
            raw_status.has_value() && !raw_status->empty()) {
            status_filter = jobs::parse_job_status(*raw_status);
            if (!status_filter.has_value()) {
                throw core::ServiceError(core::ErrorCode::ValidationError,
                                         "Invalid job status filter: " + *raw_status);
            }
        }

        const auto list = job_service_->list_jobs(limit, offset, status_filter);
        web::json::value arr = web::json::value::array(list.items.size());
        for (std::size_t i = 0; i < list.items.size(); ++i) {
            arr[i] = job_to_json(list.items[i]);
        }

        web::json::value meta = web::json::value::object();
        meta[to_utility_string("total")] = web::json::value::number(list.total_count);
        meta[to_utility_string("limit")] = web::json::value::number(limit);
        meta[to_utility_string("offset")] = web::json::value::number(offset);
        return make_success_response(200, arr, meta);
    });

    server.add_route(HttpMethod::Get, "/api/v1/jobs/{id}", [this](const HttpRequestContext& req) {
        const std::string job_id = req.path_param("id").value_or("");
        const auto found = job_service_->get_job(job_id);
        if (!found.has_value()) {
            throw core::ServiceError(core::ErrorCode::NotFound, "Job not found: " + job_id);
        }
        return make_success_response(200, job_to_json(*found));
    });

    server.add_route(HttpMethod::Get, "/api/v1/logs", [this](const HttpRequestContext& req) {
        const auto filter = parse_log_filter(req, false);
        return build_logs_response(log_repo_->query(filter));
    });

    server.add_route(HttpMethod::Get, "/api/v1/logs/search", [this](const HttpRequestContext& req) {
        const auto filter = parse_log_filter(req, true);
        return build_logs_response(log_repo_->query(filter));
    });

    server.add_route(
        HttpMethod::Get, "/api/v1/logs/severity/{level}", [this](const HttpRequestContext& req) {
            const std::string raw_level = req.path_param("level").value_or("");
            const auto parsed_sev = core::parse_severity(raw_level);
            if (!parsed_sev.has_value()) {
                throw core::ServiceError(core::ErrorCode::ValidationError,
                                         "Invalid severity level: " + raw_level);
            }
            auto filter = parse_log_filter(req, false);
            filter.severity = parsed_sev;
            return build_logs_response(log_repo_->query(filter));
        });

    server.add_route(HttpMethod::Get, "/api/v1/logs/{id}", [this](const HttpRequestContext& req) {
        const std::int64_t id = parse_positive_int64(req.path_param("id").value_or(""), "id");
        const auto found = log_repo_->find_by_id(id);
        if (!found.has_value()) {
            throw core::ServiceError(core::ErrorCode::NotFound,
                                     "Log record not found: " + std::to_string(id));
        }
        return make_success_response(200, log_to_json(*found));
    });

    server.add_route(
        HttpMethod::Get, "/api/v1/statistics", [this](const HttpRequestContext& req) {
            core::StatisticsFilter filter;
            filter.job_id = req.query_param("jobId");
            filter.from = req.query_param("from");
            filter.to = req.query_param("to");
            const auto stats = stats_repo_->compute(filter);
            return make_success_response(200, stats_to_json(stats));
        });

    server.set_export_stream_handler(
        "/api/v1/export", [this](const HttpRequestContext& ctx, web::http::http_request raw_req) {
            const auto filter = parse_log_filter(ctx, false);
            const std::string raw_fmt = ctx.query_param("format").value_or("jsonl");
            const auto fmt = core::parse_export_format(raw_fmt);
            if (!fmt.has_value()) {
                throw core::ServiceError(
                    core::ErrorCode::ValidationError,
                    "Invalid export format '" + raw_fmt + "' (expected txt, csv, or jsonl)");
            }
            export_streamer_->handle_export_request(ctx, std::move(raw_req), filter, *fmt);
        });
}

} // namespace log_analyzer::http
