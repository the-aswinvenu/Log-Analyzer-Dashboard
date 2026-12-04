#include "streams/chunked_file_reader.hpp"
#include "core/service_error.hpp"

#include <algorithm>
#include <fstream>
#include <vector>

namespace log_analyzer::streams {

ChunkedFileReader::ChunkedFileReader(std::size_t chunk_size_bytes,
                                     std::uint64_t max_file_size_bytes)
    : chunk_size_bytes_(std::max<std::size_t>(chunk_size_bytes, 4096)),
      max_file_size_bytes_(max_file_size_bytes) {}

FileReadStats ChunkedFileReader::stream_into(const std::filesystem::path& file_path,
                                             BoundedByteStream& target,
                                             const pplx::cancellation_token& token) const {
    FileReadStats stats;
    try {
        std::ifstream file(file_path, std::ios::binary);
        if (!file.is_open()) {
            throw core::ServiceError(core::ErrorCode::NotFound,
                                     "Failed to open upload file for streaming: " +
                                         file_path.filename().string());
        }

        std::vector<std::uint8_t> buffer(chunk_size_bytes_);
        while (file) {
            if (token.is_canceled()) {
                throw core::ServiceError(core::ErrorCode::Cancelled,
                                         "File streaming cancelled during shutdown");
            }

            file.read(reinterpret_cast<char*>(buffer.data()),
                      static_cast<std::streamsize>(buffer.size()));
            const auto bytes_got = static_cast<std::size_t>(file.gcount());

            if (bytes_got > 0) {
                stats.bytes_read += bytes_got;
                if (stats.bytes_read > max_file_size_bytes_) {
                    throw core::ServiceError(core::ErrorCode::PayloadTooLarge,
                                             "File exceeded maximum allowed streaming size");
                }

                if (!target.write_chunk(buffer.data(), bytes_got, token)) {
                    if (token.is_canceled()) {
                        throw core::ServiceError(core::ErrorCode::Cancelled,
                                                 "File streaming cancelled during shutdown");
                    }
                    throw core::ServiceError(core::ErrorCode::InternalError,
                                             "Stream consumer closed unexpectedly");
                }
            }

            if (file.bad()) {
                throw core::ServiceError(core::ErrorCode::StorageError,
                                         "I/O failure while reading upload file");
            }
        }

        target.close_write();
        return stats;
    } catch (...) {
        // Always propagate exception into `BoundedByteStream` so blocked consumers wake
        // immediately with the error instead of hanging forever.
        target.fail_write(std::current_exception());
        throw;
    }
}

} // namespace log_analyzer::streams
