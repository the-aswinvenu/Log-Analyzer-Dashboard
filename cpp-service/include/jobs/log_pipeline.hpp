#pragma once

#include "config/config.hpp"
#include "jobs/job_types.hpp"
#include "jobs/log_sink.hpp"
#include "jobs/upload_resolver.hpp"
#include "logging/logger.hpp"

#include <pplx/pplxtasks.h>

#include <cstddef>
#include <memory>
#include <string>

namespace log_analyzer::jobs {

/**
 * @brief End-to-end streaming analysis pipeline:
 *   ChunkedFileReader -> BoundedByteStream -> LineFramer -> ParserDispatcher -> SecurityClassifier -> Batched Sink
 */
class LogPipeline {
public:
    LogPipeline(const config::ProcessingConfig& config,
                std::shared_ptr<ILogRecordSink> sink,
                logging::Logger& logger,
                std::size_t batch_size = 500);

    [[nodiscard]] ProcessingCounts process_upload(
        const std::string& job_id,
        const ResolvedUpload& upload,
        const pplx::cancellation_token& token) const;

private:
    config::ProcessingConfig config_;
    std::shared_ptr<ILogRecordSink> sink_;
    logging::Logger& logger_;
    std::size_t batch_size_;
};

} // namespace log_analyzer::jobs
