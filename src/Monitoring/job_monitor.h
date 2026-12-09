#pragma once

#include "job.h"
#include "node.h"
#include "scheduler.h"
#include "monitoring_event.h"
#include <vector>
#include <memory>

/**
 * @brief Represents an actively executing workload tracked by the monitor.
 */
struct TrackedJob {
    std::shared_ptr<Job> job;
    std::shared_ptr<Node> node;
    uint64_t epoch = 0;
};

/**
 * @brief Subsystem responsible for tracking executing workloads, detecting completion,
 * and reclaiming resources back to compute nodes.
 * 
 * In production HPC schedulers (Slurm slurmd/slurmctld and HTCondor shadow/starter),
 * process monitoring runs asynchronously:
 * - Uses non-blocking polling (waitpid with WNOHANG) to avoid stalling the scheduler loop.
 * - Extracts process termination criteria (exit code, signal).
 * - Transitions job lifecycle states accurately (COMPLETED, FAILED).
 * - Guarantees resource reclamation upon process termination.
 * - Produces telemetry events for auditing and future failure diagnosis.
 */
class JobMonitor {
private:
    std::vector<TrackedJob> tracked_jobs_;

public:
    JobMonitor() = default;

    /**
     * @brief Begins tracking an executing job-node allocation.
     */
    void track(std::shared_ptr<Job> job, std::shared_ptr<Node> node);
    void track(std::shared_ptr<Job> job, std::shared_ptr<Node> node, uint64_t epoch);
    void track(const Allocation& allocation);

    /**
     * @brief Polls all tracked jobs non-blockingly using waitpid(WNOHANG).
     * Reclaims node resources and emits events for terminated workloads.
     */
    std::vector<MonitoringEvent> poll();

    /**
     * @brief Queries whether any jobs are currently running and under observation.
     */
    bool has_active_jobs() const;

    /**
     * @brief Number of active jobs currently under observation.
     */
    size_t active_job_count() const;

    /**
     * @brief Access currently tracked active jobs.
     */
    const std::vector<TrackedJob>& get_tracked_jobs() const;

    /**
     * @brief Estimates minimum remaining time (ms) among currently running
     * time-bounded jobs for dynamic EASY backfill slack calculation.
     * Returns -1 if no running job has a finite time limit.
     */
    int64_t estimate_min_remaining_ms() const;
};
