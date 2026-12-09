#include "workload_profiler.h"
#include <algorithm>

WorkloadProfiler::WorkloadProfiler(double ema_alpha)
    : ema_alpha_(std::clamp(ema_alpha, 0.05, 1.0)) {}

void WorkloadProfiler::record_outcome(const Job& job) {
    WorkloadStats& stats = stats_by_exec_[job.get_executable()];
    stats.total_runs++;

    int64_t runtime_ms = job.get_elapsed_time_ms();
    if (runtime_ms > 0) {
        if (stats.ema_runtime_ms <= 0.0) {
            stats.ema_runtime_ms = static_cast<double>(runtime_ms);
        } else {
            stats.ema_runtime_ms =
                ema_alpha_ * static_cast<double>(runtime_ms) +
                (1.0 - ema_alpha_) * stats.ema_runtime_ms;
        }
        stats.max_runtime_ms = std::max(stats.max_runtime_ms, runtime_ms);
    }

    JobState state = job.get_state();
    if (state == JobState::COMPLETED) {
        stats.completions++;
    } else if (job.get_failure_info().type == FailureType::TIMEOUT) {
        stats.timeouts++;
    } else if (state == JobState::FAILED || state == JobState::HELD) {
        stats.failures++;
    }
}

int64_t WorkloadProfiler::recommend_time_limit_ms(const Job& job) const {
    int64_t requested = job.get_time_limit_ms();
    if (requested <= 0) {
        return requested; // Unlimited
    }

    auto it = stats_by_exec_.find(job.get_executable());
    if (it == stats_by_exec_.end() || it->second.total_runs == 0) {
        return requested;
    }

    const WorkloadStats& stats = it->second;
    if (stats.max_runtime_ms <= 0) {
        return requested;
    }

    // Tail-aware safety margin: guard against underprediction
    double ema_bound = stats.ema_runtime_ms * 1.25;
    double peak_bound = static_cast<double>(stats.max_runtime_ms) * 1.15;
    int64_t safe_bound = static_cast<int64_t>(std::max(ema_bound, peak_bound));

    if (stats.timeouts > 0 || safe_bound > requested) {
        return std::max(requested, safe_bound);
    }
    return requested;
}

bool WorkloadProfiler::apply_proactive_sizing(Job& job) const {
    int64_t current = job.get_time_limit_ms();
    int64_t recommended = recommend_time_limit_ms(job);
    if (recommended > current) {
        job.set_time_limit_ms(recommended);
        return true;
    }
    return false;
}

const WorkloadStats* WorkloadProfiler::get_stats(const std::string& executable) const {
    auto it = stats_by_exec_.find(executable);
    if (it == stats_by_exec_.end()) {
        return nullptr;
    }
    return &it->second;
}

const std::unordered_map<std::string, WorkloadStats>& WorkloadProfiler::get_all_stats() const {
    return stats_by_exec_;
}

void WorkloadProfiler::import_stats(const std::string& executable, const WorkloadStats& stats) {
    if (!executable.empty()) {
        stats_by_exec_[executable] = stats;
    }
}
