#pragma once

#include "job.h"
#include "node.h"
#include "scheduler.h"
#include <string>
#include <memory>

/**
 * @brief Represents the outcome of an asynchronous launch attempt.
 */
struct LaunchResult {
    bool success;
    pid_t pid;
    std::string message;
};

/**
 * @brief Represents the outcome of a completed execution.
 */
struct ExecutionResult {
    bool success;
    int exit_code;
    std::string message;
};

/**
 * @brief Spawns scheduled jobs as OS processes and records launch accounting.
 * 
 * Modeled after local task launcher agents (Slurm slurmd / HTCondor condor_starter):
 * - Spawns workload using POSIX fork/execvp non-blockingly.
 * - Records assigned PID, start timestamp, and node metadata in Job.
 * - Yields control immediately to enable concurrent multi-job execution.
 */
class Executor {
public:
    Executor() = default;

    /**
     * @brief Launches an allocated job asynchronously on its assigned node.
     * Does NOT block on process completion.
     */
    LaunchResult launch(const Allocation& allocation);
    LaunchResult launch(std::shared_ptr<Job> job, std::shared_ptr<Node> node);

    /**
     * @brief Synchronous execution helper (launches and blocks until completion).
     */
    ExecutionResult execute(const Allocation& allocation);
    ExecutionResult execute(std::shared_ptr<Job> job, std::shared_ptr<Node> node);
};
