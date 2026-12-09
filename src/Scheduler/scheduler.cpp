#include "scheduler.h"
#include <limits>

Scheduler::Scheduler(SchedulingPolicy policy)
    : policy_(policy) {}

SchedulingPolicy Scheduler::get_policy() const {
    return policy_;
}

void Scheduler::set_policy(SchedulingPolicy policy) {
    policy_ = policy;
}

void Scheduler::add_node(std::shared_ptr<Node> node) {
    if (node) {
        nodes_.push_back(std::move(node));
    }
}

const std::vector<std::shared_ptr<Node>>& Scheduler::get_nodes() const {
    return nodes_;
}

std::shared_ptr<Node> Scheduler::select_node(const Job& job) const {
    std::shared_ptr<Node> best_node = nullptr;
    double best_score = (policy_ == SchedulingPolicy::BEST_FIT)
                          ? std::numeric_limits<double>::max()
                          : -std::numeric_limits<double>::max();

    for (const auto& node : nodes_) {
        if (!node || !node->can_fit(job)) {
            continue;
        }

        if (policy_ == SchedulingPolicy::FIRST_FIT) {
            return node;
        }

        // Normalized remaining capacity score across CPU, Memory, and GPU
        const Resource& res = node->get_resource();
        double rem_cpus = static_cast<double>(res.get_available_cpus() - job.get_requested_cpus());
        double rem_mem  = static_cast<double>(res.get_available_memory() - job.get_requested_memory()) / 1024.0;
        double rem_gpus = static_cast<double>(res.get_available_gpus() - job.get_requested_gpus()) * 4.0;
        double score = rem_cpus + rem_mem + rem_gpus;

        if (policy_ == SchedulingPolicy::BEST_FIT) {
            if (score < best_score) {
                best_score = score;
                best_node = node;
            }
        } else if (policy_ == SchedulingPolicy::LEAST_LOADED) {
            if (score > best_score) {
                best_score = score;
                best_node = node;
            }
        }
    }

    return best_node;
}

std::vector<Allocation> Scheduler::schedule_cycle(JobQueue& queue, int64_t head_of_line_slack_ms) {
    std::vector<Allocation> allocations;
    std::vector<int> scheduled_job_ids;
    bool head_blocked = false;

    // Iterate through queued jobs in priority order
    for (const auto& job : queue.get_jobs()) {
        if (!job || job->get_state() != JobState::IDLE) {
            continue;
        }

        // EASY Backfill guard: if the head-of-line job is blocked, only backfill
        // smaller jobs with a bounded time_limit_ms that fits within the slack window.
        if (head_blocked && head_of_line_slack_ms >= 0) {
            int64_t limit = job->get_time_limit_ms();
            if (limit <= 0 || limit > head_of_line_slack_ms) {
                continue;
            }
        }

        auto chosen_node = select_node(*job);
        if (chosen_node && chosen_node->allocate(*job)) {
            job->mark_running();
            allocations.push_back(Allocation{job, chosen_node, job->get_dispatch_epoch() + 1});
            scheduled_job_ids.push_back(job->get_id());
        } else if (scheduled_job_ids.empty()) {
            // Highest-priority IDLE job could not be placed
            head_blocked = true;
        }
    }

    // Remove placed jobs from pending queue
    for (int job_id : scheduled_job_ids) {
        queue.remove(job_id);
    }

    return allocations;
}
