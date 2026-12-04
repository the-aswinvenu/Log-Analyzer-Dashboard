#include "http/string_utils.hpp"

#include <cctype>
#include <cstdint>

namespace log_analyzer::http {

namespace {

[[nodiscard]] int hex_digit_value(char ch) noexcept {
    if (ch >= '0' && ch <= '9') {
        return ch - '0';
    }
    if (ch >= 'a' && ch <= 'f') {
        return 10 + (ch - 'a');
    }
    if (ch >= 'A' && ch <= 'F') {
        return 10 + (ch - 'A');
    }
    return -1;
}

void append_replacement_char(std::string& out) {
    out.push_back(static_cast<char>(0xEF));
    out.push_back(static_cast<char>(0xBF));
    out.push_back(static_cast<char>(0xBD));
}

} // namespace

utility::string_t to_utility_string(std::string_view utf8) {
    return utility::conversions::to_string_t(sanitize_utf8(utf8));
}

std::string to_utf8(const utility::string_t& native_str) {
    return utility::conversions::to_utf8string(native_str);
}

std::string sanitize_utf8(std::string_view input) {
    std::string out;
    out.reserve(input.size());

    std::size_t i = 0;
    const std::size_t n = input.size();
    while (i < n) {
        const auto b0 = static_cast<std::uint8_t>(input[i]);
        if (b0 <= 0x7F) {
            out.push_back(static_cast<char>(b0));
            ++i;
            continue;
        }

        // 2-byte UTF-8: C2..DF 80..BF
        if (b0 >= 0xC2 && b0 <= 0xDF && i + 1 < n) {
            const auto b1 = static_cast<std::uint8_t>(input[i + 1]);
            if ((b1 & 0xC0) == 0x80) {
                out.push_back(static_cast<char>(b0));
                out.push_back(static_cast<char>(b1));
                i += 2;
                continue;
            }
        }
        // 3-byte UTF-8
        else if (b0 >= 0xE0 && b0 <= 0xEF && i + 2 < n) {
            const auto b1 = static_cast<std::uint8_t>(input[i + 1]);
            const auto b2 = static_cast<std::uint8_t>(input[i + 2]);
            const bool valid_b1 = (b0 == 0xE0)   ? (b1 >= 0xA0 && b1 <= 0xBF)
                                  : (b0 == 0xED) ? (b1 >= 0x80 && b1 <= 0x9F)
                                                 : ((b1 & 0xC0) == 0x80);
            if (valid_b1 && (b2 & 0xC0) == 0x80) {
                out.push_back(static_cast<char>(b0));
                out.push_back(static_cast<char>(b1));
                out.push_back(static_cast<char>(b2));
                i += 3;
                continue;
            }
        }
        // 4-byte UTF-8
        else if (b0 >= 0xF0 && b0 <= 0xF4 && i + 3 < n) {
            const auto b1 = static_cast<std::uint8_t>(input[i + 1]);
            const auto b2 = static_cast<std::uint8_t>(input[i + 2]);
            const auto b3 = static_cast<std::uint8_t>(input[i + 3]);
            const bool valid_b1 = (b0 == 0xF0)   ? (b1 >= 0x90 && b1 <= 0xBF)
                                  : (b0 == 0xF4) ? (b1 >= 0x80 && b1 <= 0x8F)
                                                 : ((b1 & 0xC0) == 0x80);
            if (valid_b1 && (b2 & 0xC0) == 0x80 && (b3 & 0xC0) == 0x80) {
                out.push_back(static_cast<char>(b0));
                out.push_back(static_cast<char>(b1));
                out.push_back(static_cast<char>(b2));
                out.push_back(static_cast<char>(b3));
                i += 4;
                continue;
            }
        }

        append_replacement_char(out);
        ++i;
    }

    return out;
}

std::string url_decode(std::string_view encoded, bool plus_as_space) {
    std::string out;
    out.reserve(encoded.size());

    for (std::size_t i = 0; i < encoded.size(); ++i) {
        const char ch = encoded[i];
        if (plus_as_space && ch == '+') {
            out.push_back(' ');
        } else if (ch == '%' && i + 2 < encoded.size()) {
            const int hi = hex_digit_value(encoded[i + 1]);
            const int lo = hex_digit_value(encoded[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
                continue;
            }
            out.push_back(ch);
        } else {
            out.push_back(ch);
        }
    }
    return out;
}

std::unordered_map<std::string, std::string> parse_query_string(std::string_view raw_query) {
    std::unordered_map<std::string, std::string> result;
    if (!raw_query.empty() && raw_query.front() == '?') {
        raw_query.remove_prefix(1);
    }

    std::size_t pos = 0;
    while (pos < raw_query.size()) {
        const auto amp = raw_query.find('&', pos);
        const std::string_view pair =
            (amp == std::string_view::npos) ? raw_query.substr(pos) : raw_query.substr(pos, amp - pos);

        if (!pair.empty()) {
            const auto eq = pair.find('=');
            if (eq == std::string_view::npos) {
                std::string key = sanitize_utf8(url_decode(pair, true));
                if (!key.empty()) {
                    result[std::move(key)] = "";
                }
            } else {
                std::string key = sanitize_utf8(url_decode(pair.substr(0, eq), true));
                std::string val = sanitize_utf8(url_decode(pair.substr(eq + 1), true));
                if (!key.empty()) {
                    result[std::move(key)] = std::move(val);
                }
            }
        }

        if (amp == std::string_view::npos) {
            break;
        }
        pos = amp + 1;
    }

    return result;
}

std::string to_lower_ascii(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (unsigned char ch : input) {
        out.push_back(static_cast<char>(std::tolower(ch)));
    }
    return out;
}

} // namespace log_analyzer::http
