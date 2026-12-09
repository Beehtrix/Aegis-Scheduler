#include "job_monitor.h"
#include "failure_detector.h"
#include <sys/wait.h>
#include <signal.h>
#include <algorithm>

void JobMonitor::track(std::shared_ptr<Job> job, std::shared_ptr<Node> node) {
    if (job && node) {
        tracked_jobs_.push_back(TrackedJob{std::move(job), std::move(node)});
    }
}

void JobMonitor::track(const Allocation& allocation) {
    track(allocation.job, allocation.node);
}

std::vector<MonitoringEvent> JobMonitor::poll() {
    std::vector<MonitoringEvent> events;
    std::vector<int> finished_job_ids;

    for (auto& tracked : tracked_jobs_) {
        auto& job = tracked.job;
        auto& node = tracked.node;

        if (!job || job->get_pid() <= 0) {
            continue;
        }

        // 1. Check wall-clock timeout limit if configured
        if (job->get_time_limit_ms() > 0 && job->get_elapsed_time_ms() >= job->get_time_limit_ms()) {
            finished_job_ids.push_back(job->get_id());

            // Send SIGKILL to runaway process
            kill(job->get_pid(), SIGKILL);
            int status = 0;
            waitpid(job->get_pid(), &status, 0); // Reap zombie

            FailureInfo failure = FailureDetector::classify_process_exit(128 + SIGKILL, SIGKILL, true);
            job->record_hold(failure); // Timeouts put job on HOLD for diagnosis
            node->release(*job);

            events.push_back(MonitoringEvent{
                job->get_id(),
                node->get_id(),
                node->get_name(),
                MonitoringEventType::TIMEOUT,
                128 + SIGKILL,
                job->get_elapsed_time_ms(),
                failure,
                failure.reason
            });
            continue;
        }

        // 2. Non-blocking status check for child termination
        int status = 0;
        pid_t res = waitpid(job->get_pid(), &status, WNOHANG);

        if (res == 0) {
            // Process is still running
            continue;
        }

        if (res > 0) {
            // Process terminated
            finished_job_ids.push_back(job->get_id());

            int exit_code = -1;
            int sig = -1;
            MonitoringEventType event_type = MonitoringEventType::FAILED;
            FailureInfo failure;
            std::string message;

            if (WIFEXITED(status)) {
                exit_code = WEXITSTATUS(status);
                if (exit_code == 0) {
                    event_type = MonitoringEventType::COMPLETED;
                    job->record_completion(exit_code);
                    message = "Process exited cleanly with status 0";
                } else {
                    failure = FailureDetector::classify_process_exit(exit_code, -1);
                    if (FailureDetector::should_hold(failure.type)) {
                        event_type = MonitoringEventType::HELD;
                        job->record_hold(failure);
                    } else {
                        event_type = MonitoringEventType::FAILED;
                        job->record_failure(failure);
                    }
                    message = failure.reason;
                }
            } else if (WIFSIGNALED(status)) {
                sig = WTERMSIG(status);
                exit_code = 128 + sig;
                failure = FailureDetector::classify_process_exit(exit_code, sig);
                event_type = MonitoringEventType::FAILED;
                job->record_failure(failure);
                message = failure.reason;
            } else {
                failure = FailureInfo(FailureType::SYSTEM_ERROR, -1, -1, "Process terminated abnormally");
                event_type = MonitoringEventType::FAILED;
                job->record_failure(failure);
                message = failure.reason;
            }

            // Invariant: Reclaim allocated compute node resources immediately
            node->release(*job);

            events.push_back(MonitoringEvent{
                job->get_id(),
                node->get_id(),
                node->get_name(),
                event_type,
                exit_code,
                job->get_elapsed_time_ms(),
                failure,
                std::move(message)
            });
        } else {
            // waitpid returned -1 (e.g. ECHILD: process already reaped or invalid)
            finished_job_ids.push_back(job->get_id());
            FailureInfo failure(FailureType::SYSTEM_ERROR, -1, -1, "Failed to probe process state (ECHILD)");
            job->record_failure(failure);
            node->release(*job);

            events.push_back(MonitoringEvent{
                job->get_id(),
                node->get_id(),
                node->get_name(),
                MonitoringEventType::FAILED,
                -1,
                job->get_elapsed_time_ms(),
                failure,
                failure.reason
            });
        }
    }

    // Clean up finished jobs from the tracked active list
    if (!finished_job_ids.empty()) {
        tracked_jobs_.erase(
            std::remove_if(
                tracked_jobs_.begin(),
                tracked_jobs_.end(),
                [&finished_job_ids](const TrackedJob& tj) {
                    return std::find(finished_job_ids.begin(), finished_job_ids.end(), tj.job->get_id()) != finished_job_ids.end();
                }
            ),
            tracked_jobs_.end()
        );
    }

    return events;
}

bool JobMonitor::has_active_jobs() const {
    return !tracked_jobs_.empty();
}

size_t JobMonitor::active_job_count() const {
    return tracked_jobs_.size();
}

const std::vector<TrackedJob>& JobMonitor::get_tracked_jobs() const {
    return tracked_jobs_;
}

int64_t JobMonitor::estimate_min_remaining_ms() const {
    int64_t min_rem = -1;
    for (const auto& tracked : tracked_jobs_) {
        if (!tracked.job) continue;
        int64_t limit = tracked.job->get_time_limit_ms();
        if (limit > 0) {
            int64_t rem = std::max<int64_t>(0, limit - tracked.job->get_elapsed_time_ms());
            if (min_rem < 0 || rem < min_rem) {
                min_rem = rem;
            }
        }
    }
    return min_rem;
}
