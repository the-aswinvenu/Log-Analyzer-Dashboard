#include "core/classifier/security_classifier.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <optional>
#include <string_view>

namespace log_analyzer::core::classifier {

namespace {

[[nodiscard]] bool starts_with(std::string_view s, std::string_view prefix) noexcept {
    return s.size() >= prefix.size() && s.substr(0, prefix.size()) == prefix;
}

[[nodiscard]] bool contains_ci(std::string_view haystack, std::string_view needle) noexcept {
    if (needle.empty() || haystack.size() < needle.size()) {
        return false;
    }
    const auto it = std::search(
        haystack.begin(), haystack.end(), needle.begin(), needle.end(),
        [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); });
    return it != haystack.end();
}

[[nodiscard]] std::optional<std::uint16_t> parse_port_token(std::string_view tok) noexcept {
    if (tok.empty()) {
        return std::nullopt;
    }
    std::uint16_t port{};
    const auto [ptr, ec] = std::from_chars(tok.data(), tok.data() + tok.size(), port);
    if (ec != std::errc{} || ptr != tok.data() + tok.size() || port == 0) {
        return std::nullopt;
    }
    return port;
}

// Extracts `<ip> [port <port>]` starting after `" from "` or similar delimiter.
void extract_ip_and_port(std::string_view tail,
                         std::optional<std::string>& out_ip,
                         std::optional<std::uint16_t>& out_port) {
    while (!tail.empty() && tail.front() == ' ') {
        tail.remove_prefix(1);
    }
    if (tail.empty()) {
        return;
    }
    const auto ip_end = tail.find(' ');
    const std::string_view ip = (ip_end == std::string_view::npos) ? tail : tail.substr(0, ip_end);
    if (!ip.empty()) {
        out_ip = std::string(ip);
    }
    if (ip_end != std::string_view::npos) {
        std::string_view rest = tail.substr(ip_end + 1);
        if (starts_with(rest, "port ")) {
            rest.remove_prefix(5);
            const auto port_end = rest.find(' ');
            const std::string_view port_tok =
                (port_end == std::string_view::npos) ? rest : rest.substr(0, port_end);
            out_port = parse_port_token(port_tok);
        }
    }
}

void extract_user_from_ip_port(std::string_view segment,
                               std::optional<std::string>& out_user,
                               std::optional<std::string>& out_ip,
                               std::optional<std::uint16_t>& out_port) {
    const auto from_pos = segment.find(" from ");
    if (from_pos == std::string_view::npos) {
        return;
    }
    std::string_view user = segment.substr(0, from_pos);
    while (!user.empty() && user.front() == ' ') {
        user.remove_prefix(1);
    }
    while (!user.empty() && user.back() == ' ') {
        user.remove_suffix(1);
    }
    if (!user.empty()) {
        out_user = std::string(user);
    }
    extract_ip_and_port(segment.substr(from_pos + 6), out_ip, out_port);
}

[[nodiscard]] std::string_view trim_left(std::string_view sv) noexcept {
    while (!sv.empty() && sv.front() == ' ') {
        sv.remove_prefix(1);
    }
    return sv;
}

} // namespace

SecurityClassifier::SecurityClassifier(std::uint32_t repeated_failure_threshold,
                                       std::size_t max_tracked_ips)
    : repeated_failure_threshold_(repeated_failure_threshold == 0 ? 5 : repeated_failure_threshold),
      max_tracked_ips_(max_tracked_ips == 0 ? 1000 : max_tracked_ips) {}

void SecurityClassifier::classify(LogRecord& record) {
    if (record.is_malformed) {
        record.severity = Severity::Unknown;
        record.event_type = SecurityEventType::Malformed;
        return;
    }

    if (record.process_name == "sshd") {
        classify_sshd(record);
    } else if (record.process_name == "sudo" || record.process_name == "su") {
        classify_sudo(record);
    } else if (record.process_name == "systemd" || record.process_name == "init") {
        classify_service(record);
    } else if (record.process_name == "kernel") {
        record.event_type = SecurityEventType::SystemEvent;
        apply_keyword_severity_fallback(record);
    } else {
        // Check generic service failure/auth failure messages even from other processes.
        if (contains_ci(record.message, "authentication failure")) {
            record.event_type = SecurityEventType::AuthFailure;
            record.severity = Severity::Error;
        } else {
            record.event_type = SecurityEventType::Unrecognized;
            apply_keyword_severity_fallback(record);
        }
    }
}

void SecurityClassifier::classify_sshd(LogRecord& record) {
    const std::string_view msg = record.message;

    if (starts_with(msg, "Accepted ")) {
        const auto for_pos = msg.find(" for ");
        if (for_pos != std::string_view::npos) {
            extract_user_from_ip_port(msg.substr(for_pos + 5), record.username, record.source_ip,
                                      record.source_port);
        }
        record.event_type = SecurityEventType::SshLoginSuccess;
        if (!record.has_explicit_syslog_severity) {
            record.severity = Severity::Info;
        }
        return;
    }

    if (starts_with(msg, "Invalid user ")) {
        extract_user_from_ip_port(msg.substr(13), record.username, record.source_ip,
                                  record.source_port);
        if (record.source_ip.has_value() &&
            record_ssh_failure_and_check_burst(*record.source_ip)) {
            record.event_type = SecurityEventType::SshRepeatedFailure;
            record.severity = Severity::Critical;
        } else {
            record.event_type = SecurityEventType::SshInvalidUser;
            record.severity = Severity::Warn;
        }
        return;
    }

    if (starts_with(msg, "Failed ")) {
        const auto for_pos = msg.find(" for ");
        if (for_pos != std::string_view::npos) {
            std::string_view seg = msg.substr(for_pos + 5);
            if (starts_with(seg, "invalid user ")) {
                seg.remove_prefix(13);
            }
            extract_user_from_ip_port(seg, record.username, record.source_ip, record.source_port);
        }

        if (record.source_ip.has_value() &&
            record_ssh_failure_and_check_burst(*record.source_ip)) {
            record.event_type = SecurityEventType::SshRepeatedFailure;
            record.severity = Severity::Critical;
        } else {
            record.event_type = SecurityEventType::SshLoginFailure;
            record.severity = Severity::Warn;
        }
        return;
    }

    if (starts_with(msg, "Disconnected from ") || starts_with(msg, "Connection closed by ")) {
        // Extract username after "user " if present, plus IP/port when formatted cleanly.
        if (const auto user_pos = msg.find("user "); user_pos != std::string_view::npos) {
            std::string_view rest = msg.substr(user_pos + 5);
            const auto sp = rest.find(' ');
            if (sp != std::string_view::npos && sp > 0) {
                record.username = std::string(rest.substr(0, sp));
                extract_ip_and_port(rest.substr(sp + 1), record.source_ip, record.source_port);
            }
        }
        record.event_type = SecurityEventType::SshDisconnect;
        if (!record.has_explicit_syslog_severity) {
            record.severity = Severity::Notice;
        }
        return;
    }

    if (contains_ci(msg, "authentication failure")) {
        record.event_type = SecurityEventType::AuthFailure;
        record.severity = Severity::Error;
        return;
    }

    record.event_type = SecurityEventType::Unrecognized;
    apply_keyword_severity_fallback(record);
}

void SecurityClassifier::classify_sudo(LogRecord& record) {
    const std::string_view msg = record.message;
    const auto colon = msg.find(':');
    if (colon != std::string_view::npos) {
        std::string_view user = trim_left(msg.substr(0, colon));
        while (!user.empty() && user.back() == ' ') {
            user.remove_suffix(1);
        }
        if (!user.empty() && user.find(' ') == std::string_view::npos) {
            record.username = std::string(user);
        }
    }

    if (contains_ci(msg, "NOT in sudoers") || contains_ci(msg, "authentication failure") ||
        contains_ci(msg, "incorrect password")) {
        record.event_type = SecurityEventType::SudoFailure;
        record.severity = Severity::Error;
        return;
    }

    if (contains_ci(msg, "COMMAND=")) {
        record.event_type = SecurityEventType::SudoCommand;
        if (!record.has_explicit_syslog_severity) {
            record.severity = Severity::Notice;
        }
        return;
    }

    record.event_type = SecurityEventType::Unrecognized;
    apply_keyword_severity_fallback(record);
}

void SecurityClassifier::classify_service(LogRecord& record) {
    const std::string_view msg = record.message;
    if (starts_with(msg, "Started ")) {
        record.event_type = SecurityEventType::ServiceStart;
        if (!record.has_explicit_syslog_severity) {
            record.severity = Severity::Info;
        }
        return;
    }
    if (starts_with(msg, "Stopped ")) {
        record.event_type = SecurityEventType::ServiceStop;
        if (!record.has_explicit_syslog_severity) {
            record.severity = Severity::Info;
        }
        return;
    }
    if (contains_ci(msg, "Failed with result") || contains_ci(msg, "status=1/") ||
        contains_ci(msg, "code=exited") || contains_ci(msg, "Failed to start")) {
        record.event_type = SecurityEventType::ServiceFailure;
        record.severity = Severity::Error;
        return;
    }

    record.event_type = SecurityEventType::SystemEvent;
    apply_keyword_severity_fallback(record);
}

void SecurityClassifier::apply_keyword_severity_fallback(LogRecord& record) const {
    if (record.has_explicit_syslog_severity) {
        return;
    }

    const std::string_view msg = record.message;
    if (contains_ci(msg, "critical") || contains_ci(msg, "fatal") ||
        contains_ci(msg, "panic") || contains_ci(msg, "segfault")) {
        record.severity = Severity::Critical;
    } else if (contains_ci(msg, "error") || contains_ci(msg, "failed") ||
               contains_ci(msg, "denied")) {
        record.severity = Severity::Error;
    } else if (contains_ci(msg, "warn")) {
        record.severity = Severity::Warn;
    } else if (contains_ci(msg, "notice")) {
        record.severity = Severity::Notice;
    } else if (contains_ci(msg, "debug")) {
        record.severity = Severity::Debug;
    } else {
        record.severity = Severity::Info;
    }
}

bool SecurityClassifier::record_ssh_failure_and_check_burst(const std::string& key) {
    auto it = failure_counts_.find(key);
    if (it == failure_counts_.end()) {
        if (failure_counts_.size() >= max_tracked_ips_ && !eviction_order_.empty()) {
            failure_counts_.erase(eviction_order_.front());
            eviction_order_.pop_front();
        }
        eviction_order_.push_back(key);
        it = failure_counts_.emplace(key, 0u).first;
    }
    ++(it->second);
    return it->second >= repeated_failure_threshold_;
}

} // namespace log_analyzer::core::classifier
