#include "streams/line_framer.hpp"

#include <algorithm>
#include <utility>

namespace log_analyzer::streams {

LineFramer::LineFramer(std::size_t max_line_bytes, LineCallback callback)
    : max_line_bytes_(max_line_bytes == 0 ? 1024 * 1024 : max_line_bytes),
      callback_(std::move(callback)) {}

void LineFramer::feed(std::string_view chunk) {
    std::size_t pos = 0;
    while (pos < chunk.size()) {
        const std::size_t nl = chunk.find('\n', pos);
        if (nl == std::string_view::npos) {
            const std::string_view tail = chunk.substr(pos);
            if (!discarding_oversized_line_) {
                if (pending_.size() + tail.size() > max_line_bytes_) {
                    const std::size_t take =
                        max_line_bytes_ > pending_.size() ? (max_line_bytes_ - pending_.size()) : 0;
                    pending_.append(tail.data(), take);
                    ++line_number_;
                    if (!pending_.empty() && pending_.back() == '\r') {
                        pending_.pop_back();
                    }
                    if (callback_) {
                        callback_(FramedLine{line_number_, std::move(pending_), true});
                    }
                    pending_.clear();
                    discarding_oversized_line_ = true;
                } else {
                    pending_.append(tail.data(), tail.size());
                }
            }
            break;
        }

        const std::string_view segment = chunk.substr(pos, nl - pos);
        if (discarding_oversized_line_) {
            // Drain remainder of already-emitted oversized line until newline.
            discarding_oversized_line_ = false;
        } else if (pending_.size() + segment.size() > max_line_bytes_) {
            const std::size_t take =
                max_line_bytes_ > pending_.size() ? (max_line_bytes_ - pending_.size()) : 0;
            pending_.append(segment.data(), take);
            ++line_number_;
            if (!pending_.empty() && pending_.back() == '\r') {
                pending_.pop_back();
            }
            if (callback_) {
                callback_(FramedLine{line_number_, std::move(pending_), true});
            }
            pending_.clear();
        } else {
            pending_.append(segment.data(), segment.size());
            emit_current_line();
        }

        pos = nl + 1;
    }
}

void LineFramer::finish() {
    if (discarding_oversized_line_) {
        discarding_oversized_line_ = false;
        pending_.clear();
        return;
    }
    if (!pending_.empty()) {
        emit_current_line();
    }
}

void LineFramer::emit_current_line() {
    ++line_number_;
    // Strip trailing '\r' here rather than during `feed()` so CRLF split across
    // chunk boundaries (`...\r` | `\n...`) is normalized identically.
    if (!pending_.empty() && pending_.back() == '\r') {
        pending_.pop_back();
    }
    if (callback_) {
        callback_(FramedLine{line_number_, std::move(pending_), false});
    }
    pending_.clear();
}

} // namespace log_analyzer::streams
