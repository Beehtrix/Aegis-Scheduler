#pragma once

#include "job.h"
#include <string>
#include <unordered_map>
#include <cstdint>

/**
 * @brief Online execution telemetry aggregated per workload executable.
 * 
 * Tracks historical runtime bounds using an Exponential Moving Average (EMA)
 * to adapt to workload concept drift alongside tail-aware peak runtime tracking.
 */
struct WorkloadStats {
    int total_runs = 0;
    int completions = 0;
    int failures = 0;
    int timeouts = 0;
    double ema_runtime_ms = 0.0;
    int64_t max_runtime_ms = 0;

    double failure_rate() const {
        return total_runs > 0
            ? static_cast<double>(failures + timeouts) / static_cast<double>(total_runs)
            : 0.0;
    }
};

/**
 * @brief Online workload profiler for proactive runtime prediction and self-healing.
 * 
 * Grounded in HPC runtime-prediction and underprediction-mitigation research:
 * - Users frequently underestimate walltime limits, causing avoidable TIMEOUT kills.
 * - WorkloadProfiler learns online from completed and timed-out executions using
 *   an Exponential Moving Average (EMA) + tail-aware safety margin.
 * - Before a new job is dispatched, apply_proactive_sizing() proactively raises
 *   underestimated time limits to prevent wasted timeout/retry cycles.
 */
class WorkloadProfiler {
private:
    std::unordered_map<std::string, WorkloadStats> stats_by_exec_;
    double ema_alpha_;

public:
    explicit WorkloadProfiler(double ema_alpha = 0.3);

    /**
     * @brief Records the terminal/hold outcome of a job execution.
     */
    void record_outcome(const Job& job);

    /**
     * @brief Recommends a safe wall-clock time limit (ms) based on historical telemetry.
     * Returns the job's existing time limit if no upward adjustment is needed.
     */
    int64_t recommend_time_limit_ms(const Job& job) const;

    /**
     * @brief Proactively updates job.time_limit_ms if historical data indicates
     * the requested limit is likely to cause a timeout.
     * Returns true if the time limit was adjusted.
     */
    bool apply_proactive_sizing(Job& job) const;

    const WorkloadStats* get_stats(const std::string& executable) const;
    const std::unordered_map<std::string, WorkloadStats>& get_all_stats() const;
    void import_stats(const std::string& executable, const WorkloadStats& stats);
};
