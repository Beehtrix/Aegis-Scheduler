#include "job_monitor.h"
#include <sys/wait.h>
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
            MonitoringEventType event_type = MonitoringEventType::FAILED;
            std::string message;

            if (WIFEXITED(status)) {
                exit_code = WEXITSTATUS(status);
                if (exit_code == 0) {
                    event_type = MonitoringEventType::COMPLETED;
                    job->record_completion(exit_code);
                    message = "Process exited cleanly with status 0";
                } else {
                    event_type = MonitoringEventType::FAILED;
                    job->record_failure(exit_code);
                    message = "Process exited with non-zero exit code: " + std::to_string(exit_code);
                }
            } else if (WIFSIGNALED(status)) {
                int sig = WTERMSIG(status);
                exit_code = 128 + sig;
                event_type = MonitoringEventType::SIGNALED;
                job->record_failure(exit_code);
                message = "Process killed by signal: " + std::to_string(sig);
            } else {
                job->record_failure(-1);
                message = "Process terminated abnormally";
            }

            // Invariant: Reclaim allocated compute node resources
            node->release(*job);

            events.push_back(MonitoringEvent{
                job->get_id(),
                node->get_id(),
                node->get_name(),
                event_type,
                exit_code,
                job->get_elapsed_time_ms(),
                std::move(message)
            });
        } else {
            // waitpid returned -1 (e.g. ECHILD: process already reaped or invalid)
            finished_job_ids.push_back(job->get_id());
            job->record_failure(-1);
            node->release(*job);

            events.push_back(MonitoringEvent{
                job->get_id(),
                node->get_id(),
                node->get_name(),
                MonitoringEventType::FAILED,
                -1,
                job->get_elapsed_time_ms(),
                "Failed to probe process state (ECHILD)"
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
