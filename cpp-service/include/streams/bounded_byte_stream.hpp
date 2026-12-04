#pragma once

#include <cpprest/producerconsumerstream.h>
#include <cpprest/streams.h>
#include <pplx/pplxtasks.h>

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <mutex>
#include <vector>

namespace log_analyzer::streams {

/**
 * @brief Bounded memory wrapper around `cpprestsdk`'s `producer_consumer_buffer<uint8_t>`.
 *
 * LEARNING NOTE (cpprestsdk Backpressure):
 * `concurrency::streams::producer_consumer_buffer(alloc_size)` sets only the internal
 * allocation granularity—it does NOT block producers when the consumer falls behind!
 * Without an explicit capacity gate, streaming a huge file faster than SQLite/parsing
 * can consume it would grow RAM unboundedly. `BoundedByteStream` adds mutex/CV
 * backpressure (`max_buffered_bytes_`) plus clean EOF, error, and cancellation wakeup.
 */
class BoundedByteStream {
public:
    explicit BoundedByteStream(std::size_t max_buffered_bytes,
                               std::size_t block_alloc_size = 65536);
    ~BoundedByteStream();

    BoundedByteStream(const BoundedByteStream&) = delete;
    BoundedByteStream& operator=(const BoundedByteStream&) = delete;

    /**
     * @brief Writes a chunk into the stream, blocking if buffered bytes exceed capacity.
     * @return false if the consumer closed early or `token` was cancelled; true if written.
     */
    [[nodiscard]] bool write_chunk(const std::uint8_t* data,
                                   std::size_t size,
                                   const pplx::cancellation_token& token =
                                       pplx::cancellation_token::none());

    /**
     * @brief Reads up to `max_bytes` from the stream (blocks until data, EOF, or error).
     * @return Number of bytes copied into `out`; 0 indicates clean EOF.
     * @throws Propagates any producer exception passed to `fail(...)`.
     */
    [[nodiscard]] std::size_t read_chunk(std::vector<std::uint8_t>& out, std::size_t max_bytes);

    /**
     * @brief Signals clean EOF on the write side (idempotent).
     */
    void close_write() noexcept;

    /**
     * @brief Signals an error/cancellation on the write side so blocked readers wake immediately.
     */
    void fail_write(std::exception_ptr error) noexcept;

    /**
     * @brief Closes the read side early (for example, on client HTTP disconnect).
     */
    void close_read() noexcept;

    /**
     * @brief Exposes a `cpprestsdk` `istream` view (used by Module 19 HTTP streaming export).
     */
    [[nodiscard]] concurrency::streams::istream create_istream();

    [[nodiscard]] std::size_t capacity_bytes() const noexcept { return max_buffered_bytes_; }
    [[nodiscard]] std::size_t buffered_bytes() const noexcept { return buffer_.in_avail(); }
    [[nodiscard]] std::uint64_t total_written() const noexcept {
        return total_written_.load(std::memory_order_relaxed);
    }

private:
    std::size_t max_buffered_bytes_;
    concurrency::streams::producer_consumer_buffer<std::uint8_t> buffer_;
    std::mutex mutex_;
    std::condition_variable space_cv_;
    std::atomic<bool> write_closed_{false};
    std::atomic<bool> read_closed_{false};
    std::atomic<std::uint64_t> total_written_{0};
};

} // namespace log_analyzer::streams
