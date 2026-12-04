#include "http/router.hpp"
#include "core/service_error.hpp"
#include "http/json_codec.hpp"
#include "http/string_utils.hpp"

#include <algorithm>
#include <set>
#include <utility>

namespace log_analyzer::http {

std::string Router::normalize_path(std::string_view path) {
    if (path.empty()) {
        return "/";
    }
    std::string normalized(path);
    while (normalized.size() > 1 && normalized.back() == '/') {
        normalized.pop_back();
    }
    if (normalized.front() != '/') {
        normalized.insert(normalized.begin(), '/');
    }
    return normalized;
}

std::vector<std::string_view> Router::split_segments(std::string_view path) {
    std::vector<std::string_view> parts;
    std::size_t i = 0;
    while (i < path.size()) {
        while (i < path.size() && path[i] == '/') {
            ++i;
        }
        if (i >= path.size()) {
            break;
        }
        const std::size_t end = path.find('/', i);
        if (end == std::string_view::npos) {
            parts.push_back(path.substr(i));
            break;
        }
        parts.push_back(path.substr(i, end - i));
        i = end + 1;
    }
    return parts;
}

void Router::add_route(HttpMethod method, std::string pattern, RouteHandler handler) {
    const std::string normalized = normalize_path(pattern);
    const auto raw_segments = split_segments(normalized);

    RouteEntry entry;
    entry.method = method;
    entry.pattern = normalized;
    entry.handler = std::move(handler);

    for (const auto seg : raw_segments) {
        if (seg.size() >= 3 && seg.front() == '{' && seg.back() == '}') {
            entry.segments.push_back(Segment{true, std::string(seg.substr(1, seg.size() - 2))});
        } else {
            entry.segments.push_back(Segment{false, std::string(seg)});
            ++entry.literal_count;
        }
    }

    routes_.push_back(std::move(entry));
}

HttpResponseData Router::dispatch(HttpRequestContext request) const {
    const std::string path = normalize_path(request.path);
    request.path = path;
    const auto req_segments = split_segments(path);

    const RouteEntry* best_match = nullptr;
    std::unordered_map<std::string, std::string> best_params;
    std::set<std::string_view> allowed_methods_for_path;

    for (const auto& route : routes_) {
        if (route.segments.size() != req_segments.size()) {
            continue;
        }

        bool matched = true;
        std::unordered_map<std::string, std::string> captured;
        for (std::size_t i = 0; i < route.segments.size(); ++i) {
            const auto& seg = route.segments[i];
            if (seg.is_param) {
                captured[seg.text] = sanitize_utf8(url_decode(req_segments[i], false));
            } else if (seg.text != req_segments[i]) {
                matched = false;
                break;
            }
        }

        if (!matched) {
            continue;
        }

        allowed_methods_for_path.insert(to_string(route.method));
        if (route.method == request.method) {
            // Prefer routes with more literal segments (static beats `{param}`).
            if (best_match == nullptr || route.literal_count > best_match->literal_count) {
                best_match = &route;
                best_params = std::move(captured);
            }
        }
    }

    if (best_match == nullptr) {
        if (!allowed_methods_for_path.empty()) {
            std::string allow_header;
            for (const auto m : allowed_methods_for_path) {
                if (!allow_header.empty()) {
                    allow_header += ", ";
                }
                allow_header.append(m);
            }
            auto resp = make_error_response(405,
                                            core::ErrorCode::MethodNotAllowed,
                                            "HTTP method " + std::string(to_string(request.method)) +
                                                " is not allowed for " + path);
            resp.headers["Allow"] = std::move(allow_header);
            return resp;
        }

        return make_error_response(404,
                                   core::ErrorCode::NotFound,
                                   "Route not found: " + path);
    }

    request.path_params = std::move(best_params);
    return best_match->handler(request);
}

} // namespace log_analyzer::http
