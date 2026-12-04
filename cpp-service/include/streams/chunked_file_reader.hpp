#pragma once

#include "streams/bounded_byte_stream.hpp"

#include <pplx/pplxtasks.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>

namespace log_analyzer::streams {

struct FileReadStats {
    std::uint64_t bytes_read{0};
};

/**
 * @brief Reads a validated file in fixed chunks into a `BoundedByteStream`.
 *
 * Enforces `max_file_size` defense-in-depth while reading (even if file size changed
 * after validation), honors cancellation between chunks, and propagates EOF or I/O
 * exceptions directly through `BoundedByteStream` so consumers never hang.
 */
class ChunkedFileReader {
public:
    ChunkedFileReader(std::size_t chunk_size_bytes, std::uint64_t max_file_size_bytes);

    /**
     * @brief Streams `file_path` synchronously (designed to run inside a producer `pplx::task`).
     */
    [[nodiscard]] FileReadStats stream_into(const std::filesystem::path& file_path,
                                            BoundedByteStream& target,
                                            const pplx::cancellation_token& token =
                                                pplx::cancellation_token::none()) const;

private:
    std::size_t chunk_size_bytes_;
    std::uint64_t max_file_size_bytes_;
};

} // namespace log_analyzer::streams
