#pragma once

#include "core/log_record.hpp"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <unordered_map>

namespace log_analyzer::core::classifier {

/**
 * @brief Deterministic rule-based security classifier and entity extractor.
 *
 * Stateful ONLY per job via a bounded IP failure tracker so repeated SSH failure
 * bursts (`>= repeated_failure_threshold_`) elevate deterministically to
 * `SecurityEventType::SshRepeatedFailure` (`Severity::Critical`) in O(1) memory.
 */
class SecurityClassifier {
public:
    explicit SecurityClassifier(std::uint32_t repeated_failure_threshold = 5,
                                std::size_t max_tracked_ips = 10000);

    void classify(LogRecord& record);

private:
    void classify_sshd(LogRecord& record);
    void classify_sudo(LogRecord& record);
    void classify_service(LogRecord& record);
    void apply_keyword_severity_fallback(LogRecord& record) const;
    [[nodiscard]] bool record_ssh_failure_and_check_burst(const std::string& key);

    std::uint32_t repeated_failure_threshold_;
    std::size_t max_tracked_ips_;
    std::unordered_map<std::string, std::uint32_t> failure_counts_;
    std::deque<std::string> eviction_order_;
};

} // namespace log_analyzer::core::classifier
