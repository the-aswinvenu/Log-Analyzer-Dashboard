#include "jobs/job_store.hpp"
#include "core/service_error.hpp"

#include <algorithm>

namespace log_analyzer::jobs {

void InMemoryJobStore::create_job(const JobRecord& job) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (jobs_.find(job.job_id) != jobs_.end()) {
        throw core::ServiceError(core::ErrorCode::ValidationError,
                                 "Duplicate jobId: " + job.job_id);
    }
    jobs_.emplace(job.job_id, job);
    insertion_order_.push_back(job.job_id);
}

void InMemoryJobStore::mark_processing(const std::string& job_id, const std::string& started_at) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = jobs_.find(job_id);
    if (it == jobs_.end() || is_terminal(it->second.status)) {
        return;
    }
    it->second.status = JobStatus::Processing;
    it->second.started_at = started_at;
}

void InMemoryJobStore::mark_completed(const std::string& job_id,
                                      const ProcessingCounts& counts,
                                      const std::string& completed_at) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = jobs_.find(job_id);
    if (it == jobs_.end() || is_terminal(it->second.status)) {
        return;
    }
    it->second.status = JobStatus::Completed;
    it->second.counts = counts;
    it->second.completed_at = completed_at;
}

void InMemoryJobStore::mark_failed(const std::string& job_id,
                                   const ProcessingCounts& counts,
                                   const std::string& error_message,
                                   const std::string& completed_at) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = jobs_.find(job_id);
    if (it == jobs_.end() || is_terminal(it->second.status)) {
        return;
    }
    it->second.status = JobStatus::Failed;
    it->second.counts = counts;
    it->second.error_message = error_message;
    it->second.completed_at = completed_at;
}

std::optional<JobRecord> InMemoryJobStore::find_by_id(const std::string& job_id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = jobs_.find(job_id);
    if (it == jobs_.end()) {
        return std::nullopt;
    }
    return it->second;
}

JobListResult InMemoryJobStore::list_jobs(std::size_t limit,
                                          std::size_t offset,
                                          std::optional<JobStatus> status_filter) const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<JobRecord> filtered;
    filtered.reserve(insertion_order_.size());

    // Return newest jobs first.
    for (auto it = insertion_order_.rbegin(); it != insertion_order_.rend(); ++it) {
        const auto found = jobs_.find(*it);
        if (found == jobs_.end()) {
            continue;
        }
        if (status_filter.has_value() && found->second.status != *status_filter) {
            continue;
        }
        filtered.push_back(found->second);
    }

    JobListResult result;
    result.total_count = filtered.size();
    if (offset < filtered.size() && limit > 0) {
        const std::size_t end = std::min(filtered.size(), offset + limit);
        result.items.assign(filtered.begin() + static_cast<std::ptrdiff_t>(offset),
                            filtered.begin() + static_cast<std::ptrdiff_t>(end));
    }
    return result;
}

} // namespace log_analyzer::jobs
