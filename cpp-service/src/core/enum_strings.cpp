#include "core/security_event.hpp"
#include "core/severity.hpp"

#include <cctype>
#include <string>

namespace log_analyzer::core {

namespace {

[[nodiscard]] std::string upper_ascii(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (unsigned char ch : sv) {
        out.push_back(static_cast<char>(std::toupper(ch)));
    }
    return out;
}

} // namespace

std::string_view to_string(Severity severity) noexcept {
    switch (severity) {
    case Severity::Debug:
        return "DEBUG";
    case Severity::Info:
        return "INFO";
    case Severity::Notice:
        return "NOTICE";
    case Severity::Warn:
        return "WARN";
    case Severity::Error:
        return "ERROR";
    case Severity::Critical:
        return "CRITICAL";
    case Severity::Unknown:
        return "UNKNOWN";
    }
    return "UNKNOWN";
}

std::optional<Severity> parse_severity(std::string_view raw) noexcept {
    const std::string up = upper_ascii(raw);
    if (up == "DEBUG") {
        return Severity::Debug;
    }
    if (up == "INFO") {
        return Severity::Info;
    }
    if (up == "NOTICE") {
        return Severity::Notice;
    }
    if (up == "WARN" || up == "WARNING") {
        return Severity::Warn;
    }
    if (up == "ERROR" || up == "ERR") {
        return Severity::Error;
    }
    if (up == "CRITICAL" || up == "CRIT" || up == "ALERT" || up == "EMERG" || up == "FATAL") {
        return Severity::Critical;
    }
    if (up == "UNKNOWN") {
        return Severity::Unknown;
    }
    return std::nullopt;
}

Severity map_syslog_priority_to_severity(int priority_level) noexcept {
    // RFC 3164 / RFC 5424 syslog severity = PRI % 8 (0=Emergency .. 7=Debug).
    switch (priority_level & 0x07) {
    case 0:
    case 1:
    case 2:
        return Severity::Critical;
    case 3:
        return Severity::Error;
    case 4:
        return Severity::Warn;
    case 5:
        return Severity::Notice;
    case 6:
        return Severity::Info;
    case 7:
        return Severity::Debug;
    default:
        return Severity::Unknown;
    }
}

std::string_view to_string(SecurityEventType event_type) noexcept {
    switch (event_type) {
    case SecurityEventType::SshLoginSuccess:
        return "SSH_LOGIN_SUCCESS";
    case SecurityEventType::SshLoginFailure:
        return "SSH_LOGIN_FAILURE";
    case SecurityEventType::SshInvalidUser:
        return "SSH_INVALID_USER";
    case SecurityEventType::SshRepeatedFailure:
        return "SSH_REPEATED_FAILURE";
    case SecurityEventType::SshDisconnect:
        return "SSH_DISCONNECT";
    case SecurityEventType::SudoCommand:
        return "SUDO_COMMAND";
    case SecurityEventType::SudoFailure:
        return "SUDO_FAILURE";
    case SecurityEventType::AuthFailure:
        return "AUTH_FAILURE";
    case SecurityEventType::ServiceStart:
        return "SERVICE_START";
    case SecurityEventType::ServiceStop:
        return "SERVICE_STOP";
    case SecurityEventType::ServiceFailure:
        return "SERVICE_FAILURE";
    case SecurityEventType::SystemEvent:
        return "SYSTEM_EVENT";
    case SecurityEventType::Unrecognized:
        return "UNRECOGNIZED";
    case SecurityEventType::Malformed:
        return "MALFORMED";
    }
    return "UNRECOGNIZED";
}

std::optional<SecurityEventType> parse_security_event(std::string_view raw) noexcept {
    const std::string up = upper_ascii(raw);
    if (up == "SSH_LOGIN_SUCCESS") {
        return SecurityEventType::SshLoginSuccess;
    }
    if (up == "SSH_LOGIN_FAILURE") {
        return SecurityEventType::SshLoginFailure;
    }
    if (up == "SSH_INVALID_USER") {
        return SecurityEventType::SshInvalidUser;
    }
    if (up == "SSH_REPEATED_FAILURE") {
        return SecurityEventType::SshRepeatedFailure;
    }
    if (up == "SSH_DISCONNECT") {
        return SecurityEventType::SshDisconnect;
    }
    if (up == "SUDO_COMMAND") {
        return SecurityEventType::SudoCommand;
    }
    if (up == "SUDO_FAILURE") {
        return SecurityEventType::SudoFailure;
    }
    if (up == "AUTH_FAILURE") {
        return SecurityEventType::AuthFailure;
    }
    if (up == "SERVICE_START") {
        return SecurityEventType::ServiceStart;
    }
    if (up == "SERVICE_STOP") {
        return SecurityEventType::ServiceStop;
    }
    if (up == "SERVICE_FAILURE") {
        return SecurityEventType::ServiceFailure;
    }
    if (up == "SYSTEM_EVENT") {
        return SecurityEventType::SystemEvent;
    }
    if (up == "UNRECOGNIZED") {
        return SecurityEventType::Unrecognized;
    }
    if (up == "MALFORMED") {
        return SecurityEventType::Malformed;
    }
    return std::nullopt;
}

} // namespace log_analyzer::core
