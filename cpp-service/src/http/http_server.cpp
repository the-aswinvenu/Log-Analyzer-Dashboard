#include "http/http_server.hpp"
#include "core/service_error.hpp"
#include "http/json_codec.hpp"
#include "http/string_utils.hpp"

#include <cpprest/http_listener.h>
#include <cpprest/uri_builder.h>

#include <chrono>
#include <exception>
#include <sstream>
#include <utility>

namespace log_analyzer::http {

namespace {

[[nodiscard]] HttpMethod map_method(const web::http::method& m) {
    if (m == web::http::methods::GET) {
        return HttpMethod::Get;
    }
    if (m == web::http::methods::POST) {
        return HttpMethod::Post;
    }
    if (m == web::http::methods::PUT) {
        return HttpMethod::Put;
    }
    if (m == web::http::methods::DEL) {
        return HttpMethod::Delete;
    }
    if (m == web::http::methods::OPTIONS) {
        return HttpMethod::Options;
    }
    throw core::ServiceError(core::ErrorCode::MethodNotAllowed,
                             "Unsupported HTTP method: " + to_utf8(m));
}

} // namespace

HttpServer::HttpServer(const config::ServerConfig& config, logging::Logger& logger)
    : config_(config), logger_(logger) {
    web::uri_builder builder;
    builder.set_scheme(to_utility_string("http"));
    builder.set_host(to_utility_string(config_.host));
    builder.set_port(config_.port);
    listen_uri_ = to_utf8(builder.to_uri().to_string());
}

HttpServer::~HttpServer() {
    stop();
}

void HttpServer::add_route(HttpMethod method, std::string pattern, RouteHandler handler) {
    router_.add_route(method, std::move(pattern), std::move(handler));
}

void HttpServer::set_export_stream_handler(std::string path, RawStreamRouteHandler handler) {
    stream_route_path_ = Router::normalize_path(path);
    stream_handler_ = std::move(handler);
}

void HttpServer::start() {
    if (running_.load(std::memory_order_acquire)) {
        return;
    }

    web::http::experimental::listener::http_listener_config listener_cfg;
    listener_cfg.set_timeout(std::chrono::seconds(30));

    listener_ = std::make_unique<web::http::experimental::listener::http_listener>(
        to_utility_string(listen_uri_), listener_cfg);

    // Register a single catch-all handler so our Router receives EVERY HTTP method and
    // consistently produces JSON 404/405 responses instead of cpprestsdk's plain defaults.
    listener_->support([this](web::http::http_request request) {
        handle_raw_request(std::move(request));
    });

    logger_.info("http", "Opening HTTP listener on " + listen_uri_);
    listener_->open().get();
    running_.store(true, std::memory_order_release);
    logger_.info("http", "HTTP listener active on " + listen_uri_);
}

void HttpServer::stop() noexcept {
    if (!running_.exchange(false, std::memory_order_acq_rel)) {
        return;
    }

    try {
        if (listener_) {
            logger_.info("http", "Closing HTTP listener...");
            listener_->close().get();
            listener_.reset();
            logger_.info("http", "HTTP listener closed.");
        }
    } catch (const std::exception& ex) {
        logger_.error("http", std::string("Error while closing HTTP listener: ") + ex.what());
    } catch (...) {
        logger_.error("http", "Unknown error while closing HTTP listener.");
    }
}

void HttpServer::handle_raw_request(web::http::http_request request) {
    try {
        if (!running_.load(std::memory_order_acquire)) {
            send_response(std::move(request),
                          make_error_response(503, core::ErrorCode::ServiceBusy,
                                              "Server is shutting down"));
            return;
        }

        const auto& uri = request.request_uri();
        const std::string raw_path = sanitize_utf8(url_decode(to_utf8(uri.path()), false));
        const std::string normalized_path = Router::normalize_path(raw_path);
        const std::string raw_query = to_utf8(uri.query());

        HttpRequestContext ctx;
        ctx.method = map_method(request.method());
        ctx.path = normalized_path;
        ctx.query_params = parse_query_string(raw_query);

        for (const auto& kv : request.headers()) {
            ctx.headers[to_lower_ascii(to_utf8(kv.first))] = sanitize_utf8(to_utf8(kv.second));
        }

        // Delegate streaming GET route directly before extracting body.
        if (ctx.method == HttpMethod::Get && !stream_route_path_.empty() &&
            ctx.path == stream_route_path_ && stream_handler_) {
            stream_handler_(ctx, std::move(request));
            return;
        }

        // Non-blocking body extraction using a task-based continuation:
        // `prev_task.get()` inside `.then(...)` surfaces any socket/read error safely.
        request.extract_vector()
            .then([this, request, ctx = std::move(ctx)](
                      pplx::task<std::vector<unsigned char>> body_task) mutable {
                try {
                    const std::vector<unsigned char> bytes = body_task.get();
                    if (bytes.size() > kMaxControlJsonBodyBytes) {
                        send_response(
                            request,
                            make_error_response(413, core::ErrorCode::PayloadTooLarge,
                                                "Request body exceeds maximum allowed size"));
                        return;
                    }
                    ctx.body.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());

                    const HttpResponseData resp = router_.dispatch(std::move(ctx));
                    send_response(request, resp);
                } catch (const core::ServiceError& ex) {
                    send_response(request, make_error_response(ex.code(), ex.what()));
                } catch (const std::exception& ex) {
                    logger_.error("http", std::string("Unhandled request error: ") + ex.what());
                    send_response(request, make_error_response(500, core::ErrorCode::InternalError,
                                                               "Internal server error"));
                } catch (...) {
                    logger_.error("http", "Unknown unhandled exception in request pipeline");
                    send_response(request, make_error_response(500, core::ErrorCode::InternalError,
                                                               "Internal server error"));
                }
            })
            .then([this](pplx::task<void> reply_task) {
                // Observe any exception thrown by `request.reply(...)` itself (e.g., client disconnected).
                try {
                    reply_task.get();
                } catch (const std::exception& ex) {
                    logger_.warn("http", std::string("Failed writing HTTP response: ") + ex.what());
                } catch (...) {
                    logger_.warn("http", "Unknown failure while writing HTTP response.");
                }
            });
    } catch (const core::ServiceError& ex) {
        send_response(std::move(request), make_error_response(ex.code(), ex.what()));
    } catch (const std::exception& ex) {
        logger_.error("http", std::string("Request dispatch failure: ") + ex.what());
        send_response(std::move(request),
                      make_error_response(500, core::ErrorCode::InternalError,
                                          "Internal server error"));
    } catch (...) {
        logger_.error("http", "Unknown request dispatch failure");
        send_response(std::move(request),
                      make_error_response(500, core::ErrorCode::InternalError,
                                          "Internal server error"));
    }
}

void HttpServer::send_response(web::http::http_request request, const HttpResponseData& data) {
    web::http::http_response response(static_cast<web::http::status_code>(data.status_code));
    for (const auto& [k, v] : data.headers) {
        response.headers().add(to_utility_string(k), to_utility_string(v));
    }
    response.set_body(data.body, data.content_type);
    request.reply(response).then([this](pplx::task<void> t) {
        try {
            t.get();
        } catch (const std::exception& ex) {
            logger_.warn("http", std::string("Reply error: ") + ex.what());
        }
    });
}

} // namespace log_analyzer::http
