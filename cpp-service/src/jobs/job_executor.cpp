#include "jobs/job_executor.hpp"
#include "core/service_error.hpp"

#include <algorithm>
#include <exception>
#include <utility>

namespace log_analyzer::jobs {

JobExecutor::JobExecutor(std::size_t max_concurrent,
                         std::size_t max_queued,
                         logging::Logger& logger)
    : max_concurrent_(std::max<std::size_t>(max_concurrent, 1)),
      max_queued_(std::max<std::size_t>(max_queued, 1)),
      logger_(logger) {}

JobExecutor::~JobExecutor() {
    shutdown();
}

void JobExecutor::submit(WorkFn work) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!accepting_.load(std::memory_order_acquire)) {
        throw core::ServiceError(core::ErrorCode::ServiceBusy,
                                 "Job executor is shutting down and cannot accept new jobs");
    }

    if (active_count_ >= max_concurrent_ && queue_.size() >= max_queued_) {
        throw core::ServiceError(core::ErrorCode::ServiceBusy,
                                 "Processing queue is at capacity; try again shortly");
    }

    queue_.push_back(PendingWork{std::move(work)});
    schedule_next_locked();
}

void JobExecutor::schedule_next_locked() {
    while (accepting_.load(std::memory_order_acquire) && active_count_ < max_concurrent_ &&
           !queue_.empty()) {
        PendingWork item = std::move(queue_.front());
        queue_.pop_front();
        ++active_count_;

        const auto token = cts_.get_token();
        std::weak_ptr<JobExecutor> weak_self = weak_from_this();

        // Capture `weak_self` instead of raw `this` so async continuations never touch
        // destroyed executor state if an owner releases its shared_ptr unexpectedly.
        pplx::create_task([fn = std::move(item.fn), token]() {
            if (fn) {
                fn(token);
            }
        })
            .then([weak_self](pplx::task<void> finished_task) {
                if (auto self = weak_self.lock()) {
                    try {
                        finished_task.get();
                    } catch (const std::exception& ex) {
                        self->logger_.error(
                            "jobs", std::string("Uncaught exception in background job: ") + ex.what());
                    } catch (...) {
                        self->logger_.error("jobs", "Unknown uncaught exception in background job");
                    }
                    self->on_worker_finished();
                }
            });
    }
}

void JobExecutor::on_worker_finished() noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    if (active_count_ > 0) {
        --active_count_;
    }
    if (accepting_.load(std::memory_order_acquire)) {
        schedule_next_locked();
    }
    if (active_count_ == 0 && queue_.empty()) {
        idle_cv_.notify_all();
    }
}

void JobExecutor::shutdown() noexcept {
    if (shut_down_.exchange(true, std::memory_order_acq_rel)) {
        return;
    }

    accepting_.store(false, std::memory_order_release);
    cts_.cancel();

    {
        std::unique_lock<std::mutex> lock(mutex_);
        queue_.clear();
        idle_cv_.wait(lock, [this]() { return active_count_ == 0; });
    }
    logger_.info("jobs", "Job executor drained cleanly.");
}

std::size_t JobExecutor::active_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return active_count_;
}

std::size_t JobExecutor::queued_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return queue_.size();
}

} // namespace log_analyzer::jobs
