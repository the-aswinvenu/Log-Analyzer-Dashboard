#pragma once

#include "logging/logger.hpp"

#include <pplx/pplxtasks.h>

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>

namespace log_analyzer::jobs {

/**
 * @brief Bounded asynchronous job executor built on `pplx::task` + cancellation tokens.
 *
 * LEARNING NOTE (pplx::task Lifetime & Concurrency Control):
 * - Launching raw `pplx::create_task(...)` per request creates unbounded concurrency and
 *   risks dangling `this` pointers during service shutdown.
 * - `JobExecutor` inherits `std::enable_shared_from_this` so background continuations
 *   capture a `std::weak_ptr` (never raw `this`), caps active workers via `max_concurrent_`,
 *   caps pending work via `max_queued_`, and drains cleanly during `shutdown()`.
 */
class JobExecutor : public std::enable_shared_from_this<JobExecutor> {
public:
    using WorkFn = std::function<void(const pplx::cancellation_token&)>;

    JobExecutor(std::size_t max_concurrent,
                std::size_t max_queued,
                logging::Logger& logger);
    ~JobExecutor();

    JobExecutor(const JobExecutor&) = delete;
    JobExecutor& operator=(const JobExecutor&) = delete;

    /**
     * @brief Enqueues background work or throws `ServiceError(ServiceBusy)` when full/stopping.
     */
    void submit(WorkFn work);

    /**
     * @brief Cancels running tasks, clears unstarted queue items, and blocks until active tasks finish.
     */
    void shutdown() noexcept;

    [[nodiscard]] std::size_t active_count() const;
    [[nodiscard]] std::size_t queued_count() const;
    [[nodiscard]] bool is_shutting_down() const noexcept {
        return !accepting_.load(std::memory_order_acquire);
    }

private:
    struct PendingWork {
        WorkFn fn;
    };

    void schedule_next_locked();
    void on_worker_finished() noexcept;

    std::size_t max_concurrent_;
    std::size_t max_queued_;
    logging::Logger& logger_;

    mutable std::mutex mutex_;
    std::condition_variable idle_cv_;
    std::deque<PendingWork> queue_;
    std::size_t active_count_{0};
    std::atomic<bool> accepting_{true};
    std::atomic<bool> shut_down_{false};
    pplx::cancellation_token_source cts_;
};

} // namespace log_analyzer::jobs
