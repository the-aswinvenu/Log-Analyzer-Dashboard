#include "jobs/log_pipeline.hpp"
#include "core/classifier/security_classifier.hpp"
#include "core/parsers/log_parser.hpp"
#include "core/service_error.hpp"
#include "streams/bounded_byte_stream.hpp"
#include "streams/chunked_file_reader.hpp"
#include "streams/line_framer.hpp"

#include <algorithm>
#include <exception>
#include <utility>
#include <vector>

namespace log_analyzer::jobs {

LogPipeline::LogPipeline(const config::ProcessingConfig& config,
                         std::shared_ptr<ILogRecordSink> sink,
                         logging::Logger& logger,
                         std::size_t batch_size)
    : config_(config),
      sink_(std::move(sink)),
      logger_(logger),
      batch_size_(std::max<std::size_t>(batch_size, 1)) {}

ProcessingCounts LogPipeline::process_upload(const std::string& job_id,
                                             const ResolvedUpload& upload,
                                             const pplx::cancellation_token& token) const {
    const std::size_t chunk_size = config_.read_buffer_size;
    const std::size_t buffer_cap = std::max<std::size_t>(chunk_size * 8, 256 * 1024);

    auto stream = std::make_shared<streams::BoundedByteStream>(buffer_cap, chunk_size);
    const streams::ChunkedFileReader reader(chunk_size, config_.maximum_file_size);

    pplx::task<void> producer = pplx::create_task([&reader, upload, stream, token]() {
        (void)reader.stream_into(upload.file_path, *stream, token);
    });

    const core::parsers::ParserDispatcher parser;
    core::classifier::SecurityClassifier classifier;
    ProcessingCounts counts;
    std::vector<core::LogRecord> batch;
    batch.reserve(batch_size_);

    std::size_t logged_line_errors = 0;

    auto flush_batch = [&]() {
        if (!batch.empty() && sink_) {
            sink_->write_batch(batch);
            batch.clear();
        }
    };

    streams::LineFramer framer(
        1024 * 1024, [&](streams::LineFramer::FramedLine framed) {
            ++counts.total_lines;

            core::LogRecord record;
            try {
                if (framed.truncated) {
                    record = parser.parse("", framed.line_number, job_id);
                    record.raw_line = std::move(framed.text);
                    record.message = "Line exceeded maximum length";
                } else {
                    record = parser.parse(framed.text, framed.line_number, job_id);
                }
                classifier.classify(record);
            } catch (const std::exception& ex) {
                // Per-line isolation: never abort an entire upload because of one bad line.
                record = core::LogRecord{};
                record.job_id = job_id;
                record.line_number = framed.line_number;
                record.is_malformed = true;
                record.severity = core::Severity::Unknown;
                record.event_type = core::SecurityEventType::Malformed;
                record.raw_line = std::move(framed.text);
                record.message = std::string("Line processing error: ") + ex.what();

                if (logged_line_errors < 5) {
                    ++logged_line_errors;
                    logger_.warn("pipeline",
                                 "Isolated line error [jobId=" + job_id + ", line=" +
                                     std::to_string(framed.line_number) + "]: " + ex.what());
                }
            }

            if (record.is_malformed) {
                ++counts.malformed_lines;
            } else {
                ++counts.parsed_lines;
                if (record.event_type == core::SecurityEventType::Unrecognized) {
                    ++counts.unrecognized_lines;
                }
            }

            batch.push_back(std::move(record));
            if (batch.size() >= batch_size_) {
                flush_batch();
            }
        });

    std::exception_ptr consumer_error;
    try {
        std::vector<std::uint8_t> buf(chunk_size);
        while (true) {
            if (token.is_canceled()) {
                throw core::ServiceError(core::ErrorCode::Cancelled,
                                         "Pipeline cancelled during shutdown");
            }
            const std::size_t n = stream->read_chunk(buf, buf.size());
            if (n == 0) {
                break;
            }
            framer.feed(std::string_view(reinterpret_cast<const char*>(buf.data()), n));
        }
        framer.finish();
        flush_batch();
    } catch (...) {
        consumer_error = std::current_exception();
        stream->close_read();
    }

    std::exception_ptr producer_error;
    try {
        producer.get();
    } catch (...) {
        producer_error = std::current_exception();
    }

    if (consumer_error) {
        std::rethrow_exception(consumer_error);
    }
    if (producer_error) {
        std::rethrow_exception(producer_error);
    }

    return counts;
}

} // namespace log_analyzer::jobs
