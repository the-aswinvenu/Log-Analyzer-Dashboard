#include "http/json_codec.hpp"
#include "http/string_utils.hpp"

namespace log_analyzer::http {

namespace {

[[nodiscard]] const web::json::value* find_field(const web::json::value& obj,
                                                 std::string_view field) {
    const utility::string_t key = to_utility_string(field);
    if (!obj.is_object() || !obj.has_field(key)) {
        return nullptr;
    }
    return &obj.at(key);
}

} // namespace

std::uint16_t status_for_error(core::ErrorCode code) noexcept {
    switch (code) {
    case core::ErrorCode::InvalidRequest:
    case core::ErrorCode::ValidationError:
    case core::ErrorCode::InvalidJson:
        return 400;
    case core::ErrorCode::NotFound:
        return 404;
    case core::ErrorCode::MethodNotAllowed:
        return 405;
    case core::ErrorCode::PayloadTooLarge:
        return 413;
    case core::ErrorCode::ServiceBusy:
        return 503;
    case core::ErrorCode::ExternalServiceError:
        return 502;
    case core::ErrorCode::StorageError:
    case core::ErrorCode::Cancelled:
    case core::ErrorCode::InternalError:
        return 500;
    }
    return 500;
}

web::json::value json_string(std::string_view utf8) {
    return web::json::value::string(to_utility_string(utf8));
}

web::json::value parse_json_object(std::string_view body) {
    if (body.size() > kMaxControlJsonBodyBytes) {
        throw core::ServiceError(core::ErrorCode::PayloadTooLarge,
                                 "JSON request body exceeds maximum control payload size");
    }
    if (body.empty()) {
        throw core::ServiceError(core::ErrorCode::InvalidJson, "Request body must not be empty");
    }

    try {
        // `web::json::value::parse` expects `utility::string_t` (UTF-16 on Windows).
        web::json::value parsed = web::json::value::parse(to_utility_string(body));
        if (!parsed.is_object()) {
            throw core::ServiceError(core::ErrorCode::InvalidJson,
                                     "JSON request body must be an object");
        }
        return parsed;
    } catch (const core::ServiceError&) {
        throw;
    } catch (const web::json::json_exception& ex) {
        throw core::ServiceError(core::ErrorCode::InvalidJson,
                                 std::string("Malformed JSON payload: ") + ex.what());
    }
}

std::string require_non_empty_string(const web::json::value& obj, std::string_view field) {
    const web::json::value* val = find_field(obj, field);
    if (val == nullptr || val->is_null()) {
        throw core::ServiceError(core::ErrorCode::ValidationError,
                                 "Missing required field '" + std::string(field) + "'");
    }
    if (!val->is_string()) {
        throw core::ServiceError(core::ErrorCode::ValidationError,
                                 "Field '" + std::string(field) + "' must be a string");
    }
    std::string out = to_utf8(val->as_string());
    if (out.empty()) {
        throw core::ServiceError(core::ErrorCode::ValidationError,
                                 "Field '" + std::string(field) + "' must not be empty");
    }
    return out;
}

std::optional<std::string> optional_string(const web::json::value& obj, std::string_view field) {
    const web::json::value* val = find_field(obj, field);
    if (val == nullptr || val->is_null()) {
        return std::nullopt;
    }
    if (!val->is_string()) {
        throw core::ServiceError(core::ErrorCode::ValidationError,
                                 "Field '" + std::string(field) + "' must be a string");
    }
    return to_utf8(val->as_string());
}

std::uint64_t require_uint64(const web::json::value& obj, std::string_view field) {
    const web::json::value* val = find_field(obj, field);
    if (val == nullptr || val->is_null()) {
        throw core::ServiceError(core::ErrorCode::ValidationError,
                                 "Missing required field '" + std::string(field) + "'");
    }
    if (!val->is_number() || !val->as_number().is_uint64()) {
        throw core::ServiceError(core::ErrorCode::ValidationError,
                                 "Field '" + std::string(field) + "' must be an unsigned integer");
    }
    return val->as_number().to_uint64();
}

std::optional<std::uint64_t> optional_uint64(const web::json::value& obj, std::string_view field) {
    const web::json::value* val = find_field(obj, field);
    if (val == nullptr || val->is_null()) {
        return std::nullopt;
    }
    if (!val->is_number() || !val->as_number().is_uint64()) {
        throw core::ServiceError(core::ErrorCode::ValidationError,
                                 "Field '" + std::string(field) + "' must be an unsigned integer");
    }
    return val->as_number().to_uint64();
}

HttpResponseData make_success_response(std::uint16_t status_code,
                                       const web::json::value& data,
                                       std::optional<web::json::value> meta) {
    web::json::value root = web::json::value::object();
    root[to_utility_string("success")] = web::json::value::boolean(true);
    root[to_utility_string("data")] = data;
    if (meta.has_value()) {
        root[to_utility_string("meta")] = *meta;
    }

    HttpResponseData response;
    response.status_code = status_code;
    response.content_type = "application/json; charset=utf-8";
    response.body = to_utf8(root.serialize());
    return response;
}

HttpResponseData make_error_response(std::uint16_t status_code,
                                     core::ErrorCode code,
                                     std::string_view message) {
    web::json::value err = web::json::value::object();
    err[to_utility_string("code")] = json_string(core::to_string(code));
    err[to_utility_string("message")] = json_string(message);

    web::json::value root = web::json::value::object();
    root[to_utility_string("success")] = web::json::value::boolean(false);
    root[to_utility_string("error")] = std::move(err);

    HttpResponseData response;
    response.status_code = status_code;
    response.content_type = "application/json; charset=utf-8";
    response.body = to_utf8(root.serialize());
    return response;
}

HttpResponseData make_error_response(core::ErrorCode code, std::string_view message) {
    return make_error_response(status_for_error(code), code, message);
}

} // namespace log_analyzer::http
