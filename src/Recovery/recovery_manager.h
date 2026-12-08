#pragma once

#include "job.h"
#include "job_queue.h"
#include "recovery_action.h"
#include <vector>
#include <memory>

/**
 * @brief Diagnoses quarantined (HELD) and failed jobs and executes recovery policies.
 * 
 * Bridges Failure Detection and automated remediation:
 * - Evaluates FailureInfo attached to HELD jobs.
 * - For TIMEOUT failures within retry budget: doubles wall-clock limit and re-queues.
 * - For SYSTEM_ERROR failures within retry budget: releases and re-queues.
 * - For EXECUTION_ERROR (missing binary / permission denied): keeps HELD for operator fix.
 * - For APPLICATION_ERROR / CRASH_SIGNAL: marks as unrecoverable.
 */
class RecoveryManager {
public:
    RecoveryManager() = default;

    /**
     * @brief Diagnoses a single job and applies recovery policy if eligible.
     * Re-submits recovered jobs to `queue`.
     */
    RecoveryRecord diagnose_and_recover(const std::shared_ptr<Job>& job, JobQueue& queue) const;

    /**
     * @brief Evaluates a list of quarantined HELD jobs.
     * Removes jobs that were released/re-queued from `held_jobs`.
     */
    std::vector<RecoveryRecord> process_held_jobs(std::vector<std::shared_ptr<Job>>& held_jobs,
                                                  JobQueue& queue) const;
};
