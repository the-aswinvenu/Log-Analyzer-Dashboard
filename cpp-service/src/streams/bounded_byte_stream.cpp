#include "streams/bounded_byte_stream.hpp"

#include <algorithm>
#include <chrono>
#include <utility>

namespace log_analyzer::streams {

BoundedByteStream::BoundedByteStream(std::size_t max_buffered_bytes, std::size_t block_alloc_size)
    : max_buffered_bytes_(std::max<std::size_t>(max_buffered_bytes, 4096)),
      buffer_(std::max<std::size_t>(block_alloc_size, 4096)) {}

BoundedByteStream::~BoundedByteStream() {
    close_read();
    close_write();
}

bool BoundedByteStream::write_chunk(const std::uint8_t* data,
                                    std::size_t size,
                                    const pplx::cancellation_token& token) {
    if (size == 0) {
        return !write_closed_.load(std::memory_order_acquire) &&
               !read_closed_.load(std::memory_order_acquire) && !token.is_canceled();
    }

    // Backpressure gate: pause producer if unread bytes in `producer_consumer_buffer`
    // reach `max_buffered_bytes_`. A brief `wait_for` also handles external `istream`
    // consumers (such as cpprestsdk's HTTP response sender in Module 19) that drain
    // the buffer without invoking `read_chunk()`.
    {
        std::unique_lock<std::mutex> lock(mutex_);
        while (buffer_.in_avail() >= max_buffered_bytes_) {
            if (write_closed_.load(std::memory_order_acquire) ||
                read_closed_.load(std::memory_order_acquire) || !buffer_.can_write() ||
                token.is_canceled()) {
                return false;
            }
            space_cv_.wait_for(lock, std::chrono::milliseconds(5));
        }
    }

    if (write_closed_.load(std::memory_order_acquire) ||
        read_closed_.load(std::memory_order_acquire) || !buffer_.can_write() ||
        token.is_canceled()) {
        return false;
    }

    try {
        const std::size_t written = buffer_.putn_nocopy(data, size).get();
        total_written_.fetch_add(written, std::memory_order_relaxed);
        return written == size;
    } catch (...) {
        return false;
    }
}

std::size_t BoundedByteStream::read_chunk(std::vector<std::uint8_t>& out, std::size_t max_bytes) {
    if (max_bytes == 0) {
        return 0;
    }
    if (out.size() < max_bytes) {
        out.resize(max_bytes);
    }

    const std::size_t read = buffer_.getn(out.data(), max_bytes).get();
    // Wake blocked producer immediately whenever consumer frees buffer space.
    space_cv_.notify_all();
    return read;
}

void BoundedByteStream::close_write() noexcept {
    if (write_closed_.exchange(true, std::memory_order_acq_rel)) {
        return;
    }
    try {
        buffer_.close(std::ios_base::out).get();
    } catch (...) {
    }
    space_cv_.notify_all();
}

void BoundedByteStream::fail_write(std::exception_ptr error) noexcept {
    if (write_closed_.exchange(true, std::memory_order_acq_rel)) {
        return;
    }
    try {
        buffer_.close(std::ios_base::out, std::move(error)).get();
    } catch (...) {
    }
    space_cv_.notify_all();
}

void BoundedByteStream::close_read() noexcept {
    if (read_closed_.exchange(true, std::memory_order_acq_rel)) {
        return;
    }
    try {
        buffer_.close(std::ios_base::in).get();
    } catch (...) {
    }
    space_cv_.notify_all();
}

concurrency::streams::istream BoundedByteStream::create_istream() {
    return buffer_.create_istream();
}

} // namespace log_analyzer::streams
