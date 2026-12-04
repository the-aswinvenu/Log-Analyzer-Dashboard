#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace log_analyzer::jobs {

struct ResolvedUpload {
    std::string upload_id;
    std::filesystem::path file_path;
    std::uint64_t file_size_bytes{0};
};

/**
 * @brief Resolves opaque Express upload IDs strictly inside the configured upload root.
 *
 * Security invariant: C++ NEVER accepts raw filesystem paths from HTTP callers.
 * It validates `uploadId` against a strict character whitelist (`[A-Za-z0-9_-]{8,128}`),
 * canonicalizes both root and target, blocks symlinks/junctions escaping the root,
 * and enforces regular-file + file-size bounds.
 */
class UploadResolver {
public:
    UploadResolver(std::filesystem::path upload_root, std::uint64_t max_file_size_bytes);

    [[nodiscard]] static bool is_valid_upload_id(std::string_view upload_id) noexcept;

    /**
     * @throws core::ServiceError (ValidationError / NotFound / PayloadTooLarge).
     */
    [[nodiscard]] ResolvedUpload resolve(std::string_view upload_id) const;

    [[nodiscard]] const std::filesystem::path& upload_root() const noexcept {
        return upload_root_;
    }

private:
    std::filesystem::path upload_root_;
    std::uint64_t max_file_size_bytes_;
};

} // namespace log_analyzer::jobs
