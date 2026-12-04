#pragma once

#include "http/http_types.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace log_analyzer::http {

/**
 * @brief Deterministic REST path router supporting static segments and `{param}` captures.
 *
 * Literal segments always outrank parameterized segments (for example,
 * `/api/v1/logs/search` matches before `/api/v1/logs/{id}` regardless of
 * registration order). Distinguishes `404 Not Found` from `405 Method Not Allowed`.
 */
class Router {
public:
    void add_route(HttpMethod method, std::string pattern, RouteHandler handler);

    /**
     * @brief Dispatches a request to its matching handler, or generates a `404`/`405`
     *        JSON error response.
     */
    [[nodiscard]] HttpResponseData dispatch(HttpRequestContext request) const;

    /**
     * @brief Normalizes a URL path (collapsing trailing slashes except for "/").
     */
    [[nodiscard]] static std::string normalize_path(std::string_view path);

private:
    struct Segment {
        bool is_param{false};
        std::string text; // Literal text or parameter name without braces
    };

    struct RouteEntry {
        HttpMethod method;
        std::string pattern;
        std::vector<Segment> segments;
        std::size_t literal_count{0};
        RouteHandler handler;
    };

    std::vector<RouteEntry> routes_;

    [[nodiscard]] static std::vector<std::string_view> split_segments(std::string_view path);
};

} // namespace log_analyzer::http
