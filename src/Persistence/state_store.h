#pragma once

#include "job.h"
#include "workload_profiler.h"
#include <string>
#include <vector>
#include <memory>
#include <unordered_map>

/**
 * @brief Lightweight, line-oriented state persistence for Aegis Scheduler.
 * 
 * Modeled after Slurm's StateSaveLocation and HTCondor's job_queue.log:
 * - Persists WorkloadProfiler online EMA/peak telemetry across restarts.
 * - Persists active/queued/held Job definitions so pending and quarantined
 *   workloads can be restored after a scheduler restart.
 */
class StateStore {
public:
    static bool save_profiler(const std::string& path,
                              const std::unordered_map<std::string, WorkloadStats>& stats);

    static bool load_profiler(const std::string& path,
                              WorkloadProfiler& profiler);

    static bool save_jobs(const std::string& path,
                          const std::vector<std::shared_ptr<Job>>& jobs);

    static std::vector<std::shared_ptr<Job>> load_jobs(const std::string& path);
};
