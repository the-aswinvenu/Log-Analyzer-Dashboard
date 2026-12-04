#pragma once

#include "core/log_record.hpp"

#include <vector>

namespace log_analyzer::jobs {

/**
 * @brief Batch persistence sink consumed by `LogPipeline`.
 */
class ILogRecordSink {
public:
    virtual ~ILogRecordSink() = default;
    virtual void write_batch(const std::vector<core::LogRecord>& batch) = 0;
};

} // namespace log_analyzer::jobs
