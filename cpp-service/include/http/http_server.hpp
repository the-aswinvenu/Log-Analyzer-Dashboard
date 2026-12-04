#pragma once

#include "config/config.hpp"
#include "http/http_types.hpp"
#include "http/router.hpp"
#include "logging/logger.hpp"

#include <atomic>
#include <functional>
#include <memory>
#include <string>

namespace web::http {
class http_request;
}

namespace web::http::experimental::listener {
class http_listener;
}

namespace log_analyzer::http {

/**
 * @brief Hook allowing streaming routes (such as Module 19 `/api/v1/export`) to reply
 *        directly with a `cpprestsdk` `concurrency::streams::istream` without coupling
 *        standard JSON endpoints to `web::http::http_request`.
 */
using RawStreamRouteHandler =
    std::function<void(const HttpRequestContext& ctx, web::http::http_request raw_request)>;

/**
 * @brief Manages the `cpprestsdk` `http_listener` lifecycle, routing, and exception safety.
 *
 * LEARNING NOTE (cpprestsdk HTTP Listener):
 * - On Windows, `http_listener` defaults to Windows HTTP Server API (`HTTP.sys`).
 *   Binding `127.0.0.1:<port>` works as a normal user without admin rights, whereas
 *   wildcard hosts (`0.0.0.0`, `+`) require elevated `netsh http add urlacl` rules.
 * - `open()` and `close()` return `pplx::task<void>`; calling `.get()` turns listener
 *   startup/teardown into deterministic synchronous steps inside `Application`.
 */
class HttpServer {
public:
    HttpServer(const config::ServerConfig& config, logging::Logger& logger);
    ~HttpServer();

    HttpServer(const HttpServer&) = delete;
    HttpServer& operator=(const HttpServer&) = delete;
    HttpServer(HttpServer&&) = delete;
    HttpServer& operator=(HttpServer&&) = delete;

    void add_route(HttpMethod method, std::string pattern, RouteHandler handler);
    void set_export_stream_handler(std::string path, RawStreamRouteHandler handler);

    /**
     * @brief Opens the HTTP listener and begins dispatching incoming requests.
     * @throws std::exception if the address/port cannot be bound.
     */
    void start();

    /**
     * @brief Stops accepting new requests and closes the listener cleanly (idempotent).
     */
    void stop() noexcept;

    [[nodiscard]] bool is_running() const noexcept {
        return running_.load(std::memory_order_acquire);
    }

    [[nodiscard]] std::string listen_uri() const { return listen_uri_; }

private:
    void handle_raw_request(web::http::http_request request);
    void send_response(web::http::http_request request, const HttpResponseData& data);

    config::ServerConfig config_;
    logging::Logger& logger_;
    Router router_;
    std::string listen_uri_;

    std::string stream_route_path_;
    RawStreamRouteHandler stream_handler_;

    std::unique_ptr<web::http::experimental::listener::http_listener> listener_;
    std::atomic<bool> running_{false};
};

} // namespace log_analyzer::http
