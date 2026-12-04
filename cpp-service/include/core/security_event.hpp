#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace log_analyzer::core {

enum class SecurityEventType {
    SshLoginSuccess,
    SshLoginFailure,
    SshInvalidUser,
    SshRepeatedFailure,
    SshDisconnect,
    SudoCommand,
    SudoFailure,
    AuthFailure,
    ServiceStart,
    ServiceStop,
    ServiceFailure,
    SystemEvent,
    Unrecognized,
    Malformed,
};

[[nodiscard]] std::string_view to_string(SecurityEventType event_type) noexcept;
[[nodiscard]] std::optional<SecurityEventType> parse_security_event(std::string_view raw) noexcept;

} // namespace log_analyzer::core
