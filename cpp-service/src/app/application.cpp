#include "app/application.hpp"
#include "database/schema_manager.hpp"

#include <chrono>
#include <csignal>
#include <sstream>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace log_analyzer::app {

namespace {

std::atomic<Application*> g_active_app{nullptr};
std::atomic<bool> g_os_signal_received{false};

void handle_posix_signal(int /*signal_number*/) {
    g_os_signal_received.store(true, std::memory_order_relaxed);
}

#ifdef _WIN32
BOOL WINAPI handle_windows_console_ctrl(DWORD ctrl_type) {
    if (ctrl_type == CTRL_C_EVENT || ctrl_type == CTRL_CLOSE_EVENT ||
        ctrl_type == CTRL_BREAK_EVENT || ctrl_type == CTRL_SHUTDOWN_EVENT) {
        g_os_signal_received.store(true, std::memory_order_relaxed);
        if (Application* app = g_active_app.load(std::memory_order_acquire)) {
            app->request_shutdown();
        }
        return TRUE;
    }
    return FALSE;
}
#endif

class ScopedSignalRegistration {
public:
    explicit ScopedSignalRegistration(Application* app) noexcept {
        g_os_signal_received.store(false, std::memory_order_relaxed);
        g_active_app.store(app, std::memory_order_release);
        prev_sigint_ = std::signal(SIGINT, handle_posix_signal);
        prev_sigterm_ = std::signal(SIGTERM, handle_posix_signal);
#ifdef _WIN32
        SetConsoleCtrlHandler(handle_windows_console_ctrl, TRUE);
#endif
    }

    ~ScopedSignalRegistration() {
#ifdef _WIN32
        SetConsoleCtrlHandler(handle_windows_console_ctrl, FALSE);
#endif
        std::signal(SIGINT, prev_sigint_);
        std::signal(SIGTERM, prev_sigterm_);
        g_active_app.store(nullptr, std::memory_order_release);
    }

    ScopedSignalRegistration(const ScopedSignalRegistration&) = delete;
    ScopedSignalRegistration& operator=(const ScopedSignalRegistration&) = delete;

private:
    using SignalHandler = void (*)(int);
    SignalHandler prev_sigint_{SIG_DFL};
    SignalHandler prev_sigterm_{SIG_DFL};
};

} // namespace

Application::Application(std::filesystem::path config_path, logging::LogLevel log_level)
    : config_path_(std::move(config_path)), logger_(log_level) {}

Application::~Application() {
    shutdown();
}

void Application::initialize() {
    if (initialized_.load(std::memory_order_acquire)) {
        return;
    }

    started_at_ = std::chrono::steady_clock::now();
    logger_.info("app", "Loading configuration from: " + config_path_.string());
    config_ = config::load_config(config_path_);

    // Resolve relative storage paths against the service root inferred from `config_path_`
    // (e.g. `cpp-service/` when loading `cpp-service/config/service.conf`), rather than
    // the caller's working directory, so launching from repo root, `build/Debug/`, or
    // `cpp-service/` always resolves `../backend/uploads` and `./data/logs.db` identically.
    const auto config_abs =
        std::filesystem::weakly_canonical(std::filesystem::absolute(config_path_));
    const auto config_dir = config_abs.parent_path();
    const auto service_base =
        (config_dir.filename() == "config" && config_dir.has_parent_path())
            ? config_dir.parent_path()
            : config_dir;

    auto resolve_storage_path = [&service_base](const std::filesystem::path& p) {
        const std::filesystem::path combined = p.is_absolute() ? p : (service_base / p);
        return std::filesystem::weakly_canonical(combined);
    };

    config_.storage.upload_directory = resolve_storage_path(config_.storage.upload_directory);
    config_.storage.database_path = resolve_storage_path(config_.storage.database_path);

    const auto& resolved_upload_dir = config_.storage.upload_directory;
    const auto& resolved_db_path = config_.storage.database_path;

    std::filesystem::create_directories(resolved_upload_dir);

    std::ostringstream summary;
    summary << "Configuration loaded [bind=" << config_.server.host << ':' << config_.server.port
            << ", threads=" << config_.server.worker_threads
            << ", upload_dir=" << resolved_upload_dir.string()
            << ", db_path=" << resolved_db_path.string()
            << ", express=" << config_.express.base_url << config_.express.callback_endpoint
            << ", max_file_size=" << config_.processing.maximum_file_size
            << ", read_buffer=" << config_.processing.read_buffer_size
            << ", max_jobs=" << config_.processing.maximum_concurrent_jobs << "]";
    logger_.info("app", summary.str());

    database_ = std::make_shared<database::SqliteDatabase>(resolved_db_path);
    database::SchemaManager::initialize_schema(*database_);
    job_repo_ = std::make_shared<database::SqliteJobRepository>(database_);
    const std::size_t recovered =
        job_repo_->recover_orphaned_jobs(jobs::JobService::current_utc_timestamp());
    if (recovered > 0) {
        logger_.warn("db", "Recovered " + std::to_string(recovered) +
                               " orphaned job(s) from previous run");
    }

    log_repo_ = std::make_shared<database::SqliteLogRepository>(database_);
    stats_repo_ = std::make_shared<database::SqliteStatisticsRepository>(database_);

    callback_client_ = std::make_shared<http::CppRestCallbackClient>(config_.express, logger_);
    job_executor_ = std::make_shared<jobs::JobExecutor>(
        config_.processing.maximum_concurrent_jobs,
        config_.processing.maximum_concurrent_jobs * 4,
        logger_);

    log_pipeline_ = std::make_shared<jobs::LogPipeline>(
        config_.processing, log_repo_, logger_, 500);

    auto pipeline = log_pipeline_;
    job_service_ = std::make_shared<jobs::JobService>(
        config_, job_repo_, job_executor_, callback_client_, logger_,
        [pipeline](const std::string& job_id,
                   const jobs::ResolvedUpload& upload,
                   const pplx::cancellation_token& token) {
            return pipeline->process_upload(job_id, upload, token);
        });

    export_streamer_ = std::make_shared<streams::ExportStreamer>(log_repo_, logger_);
    api_handlers_ = std::make_unique<http::ApiHandlers>(
        config_, started_at_, job_executor_, job_service_, log_repo_, stats_repo_,
        export_streamer_);
    http_server_ = std::make_unique<http::HttpServer>(config_.server, logger_);
    api_handlers_->register_all(*http_server_);

    initialized_.store(true, std::memory_order_release);
}

int Application::run() {
    if (!initialized_.load(std::memory_order_acquire)) {
        initialize();
    }

    http_server_->start();
    ScopedSignalRegistration signal_guard(this);
    logger_.info("app", "Service initialized and running. Press Ctrl+C to stop.");

    {
        std::unique_lock<std::mutex> lock(wait_mutex_);
        while (!shutdown_requested_.load(std::memory_order_acquire) &&
               !g_os_signal_received.load(std::memory_order_acquire)) {
            wait_cv_.wait_for(lock, std::chrono::milliseconds(100));
        }
    }

    logger_.info("app", "Shutdown signal received; stopping service...");
    shutdown();
    return 0;
}

void Application::request_shutdown() noexcept {
    shutdown_requested_.store(true, std::memory_order_release);
    wait_cv_.notify_all();
}

void Application::shutdown() noexcept {
    if (shut_down_.exchange(true, std::memory_order_acq_rel)) {
        return;
    }

    request_shutdown();
    if (http_server_) {
        http_server_->stop();
    }
    if (export_streamer_) {
        export_streamer_->shutdown();
    }
    if (job_executor_) {
        job_executor_->shutdown();
    }
    if (initialized_.load(std::memory_order_acquire)) {
        logger_.info("app", "Service shutdown complete.");
    }
}

} // namespace log_analyzer::app
