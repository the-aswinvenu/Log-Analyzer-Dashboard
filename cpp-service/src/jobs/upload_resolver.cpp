#include "jobs/upload_resolver.hpp"
#include "core/service_error.hpp"

#include <cctype>
#include <system_error>
#include <utility>

namespace log_analyzer::jobs {

namespace {

[[nodiscard]] bool is_allowed_id_char(unsigned char ch) noexcept {
    return std::isalnum(ch) != 0 || ch == '-' || ch == '_';
}

// Verifies `child` stays strictly beneath `root` using path-component comparison
// (`lexically_relative`), avoiding naive string-prefix pitfalls like `/uploads_evil`.
[[nodiscard]] bool is_strictly_inside_root(const std::filesystem::path& root,
                                           const std::filesystem::path& child) {
    const std::filesystem::path rel = child.lexically_relative(root);
    if (rel.empty()) {
        return false;
    }
    const auto first = *rel.begin();
    return first != ".." && first != ".";
}

} // namespace

UploadResolver::UploadResolver(std::filesystem::path upload_root, std::uint64_t max_file_size_bytes)
    : upload_root_(std::move(upload_root)), max_file_size_bytes_(max_file_size_bytes) {}

bool UploadResolver::is_valid_upload_id(std::string_view upload_id) noexcept {
    if (upload_id.size() < 8 || upload_id.size() > 128) {
        return false;
    }
    for (unsigned char ch : upload_id) {
        if (!is_allowed_id_char(ch)) {
            return false;
        }
    }
    return true;
}

ResolvedUpload UploadResolver::resolve(std::string_view upload_id) const {
    if (!is_valid_upload_id(upload_id)) {
        throw core::ServiceError(
            core::ErrorCode::ValidationError,
            "Invalid uploadId format (expected 8-128 alphanumeric, '-', or '_' characters)");
    }

    std::error_code ec;
    const auto canonical_root = std::filesystem::weakly_canonical(upload_root_, ec);
    if (ec || !std::filesystem::exists(canonical_root, ec) ||
        !std::filesystem::is_directory(canonical_root, ec)) {
        throw core::ServiceError(core::ErrorCode::StorageError,
                                 "Configured upload directory is unavailable");
    }

    const std::filesystem::path candidate = canonical_root / std::filesystem::u8path(upload_id);
    if (!std::filesystem::exists(candidate, ec)) {
        throw core::ServiceError(core::ErrorCode::NotFound,
                                 "Upload file not found for uploadId: " + std::string(upload_id));
    }

    const auto canonical_file = std::filesystem::canonical(candidate, ec);
    if (ec || !is_strictly_inside_root(canonical_root, canonical_file)) {
        throw core::ServiceError(core::ErrorCode::ValidationError,
                                 "Resolved upload path escapes configured upload root");
    }

    if (!std::filesystem::is_regular_file(canonical_file, ec)) {
        throw core::ServiceError(core::ErrorCode::ValidationError,
                                 "Upload target is not a regular file");
    }

    const std::uint64_t size = std::filesystem::file_size(canonical_file, ec);
    if (ec) {
        throw core::ServiceError(core::ErrorCode::StorageError,
                                 "Unable to inspect upload file size");
    }
    if (size == 0) {
        throw core::ServiceError(core::ErrorCode::ValidationError,
                                 "Uploaded file is empty (0 bytes)");
    }
    if (size > max_file_size_bytes_) {
        throw core::ServiceError(core::ErrorCode::PayloadTooLarge,
                                 "Uploaded file exceeds maximum_file_size limit");
    }

    return ResolvedUpload{std::string(upload_id), canonical_file, size};
}

} // namespace log_analyzer::jobs
