#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace log_analyzer::http {

enum class HttpMethod {
    Get,
    Post,
    Put,
    Delete,
    Options,
};

[[nodiscard]] inline std::string_view to_string(HttpMethod method) noexcept {
    switch (method) {
    case HttpMethod::Get:
        return "GET";
    case HttpMethod::Post:
        return "POST";
    case HttpMethod::Put:
        return "PUT";
    case HttpMethod::Delete:
        return "DELETE";
    case HttpMethod::Options:
        return "OPTIONS";
    }
    return "UNKNOWN";
}

/**
 * @brief Library-agnostic representation of an incoming HTTP request.
 *
 * Isolating route handlers from `web::http::http_request` (cpprestsdk) means
 * Stage 3's migration to POCO (`Poco::Net::HTTPServerRequest`) only touches
 * the `HttpServer` adapter, leaving every endpoint handler untouched.
 */
struct HttpRequestContext {
    HttpMethod method{HttpMethod::Get};
    std::string path;                                          // Normalized UTF-8 path (e.g. "/api/v1/logs/42")
    std::unordered_map<std::string, std::string> path_params;  // Extracted "{param}" segments
    std::unordered_map<std::string, std::string> query_params; // Decoded query string pairs
    std::unordered_map<std::string, std::string> headers;      // Lowercased header names
    std::string body;                                          // UTF-8 request body

    [[nodiscard]] std::optional<std::string> path_param(std::string_view key) const {
        const auto it = path_params.find(std::string(key));
        if (it == path_params.end()) {
            return std::nullopt;
        }
        return it->second;
    }

    [[nodiscard]] std::optional<std::string> query_param(std::string_view key) const {
        const auto it = query_params.find(std::string(key));
        if (it == query_params.end()) {
            return std::nullopt;
        }
        return it->second;
    }

    [[nodiscard]] std::optional<std::string> header(std::string_view lower_key) const {
        const auto it = headers.find(std::string(lower_key));
        if (it == headers.end()) {
            return std::nullopt;
        }
        return it->second;
    }
};

/**
 * @brief Library-agnostic buffered HTTP response returned by standard JSON handlers.
 */
struct HttpResponseData {
    std::uint16_t status_code{200};
    std::string content_type{"application/json; charset=utf-8"};
    std::unordered_map<std::string, std::string> headers;
    std::string body;
};

using RouteHandler = std::function<HttpResponseData(const HttpRequestContext&)>;

} // namespace log_analyzer::http
