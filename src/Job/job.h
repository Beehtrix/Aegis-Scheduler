#pragma once

#include "job_state.h"
#include "failure_info.h"
#include <string>
#include <vector>
#include <chrono>
#include <sys/types.h>

/**
 * @brief Represents a compute job and its lifecycle/execution state.
 * 
 * In addition to workload specification and resource requests,
 * Job tracks runtime accounting metadata and placement requirements
 * (similar to Slurm job records and HTCondor Job ClassAd attributes):
 * - CPU, memory, and GPU requirements
 * - Partition and node feature constraints
 * - Assigned process ID (PID) and compute node ID
 * - Start and completion timestamps
 * - Process exit code, failure diagnostics, and retry accounting
 */
class Job
{
private:
    int id_;
    std::string owner_;

    std::string executable_;
    std::vector<std::string> arguments_;

    int requested_cpus_;
    int requested_memory_;
    int requested_gpus_;
    int priority_;

    // Placement constraints (HTCondor Requirements / Slurm constraints)
    std::string required_partition_;
    std::vector<std::string> required_features_;

    JobState state_;

    // Execution & accounting metadata
    pid_t pid_;
    int assigned_node_id_;
    uint64_t dispatch_epoch_;
    std::chrono::system_clock::time_point start_time_;
    std::chrono::system_clock::time_point end_time_;
    int exit_code_;
    int64_t time_limit_ms_; // 0 = unlimited

    // Retry & recovery metadata
    int retry_count_;
    int max_retries_;

    // Failure diagnostic metadata
    FailureInfo failure_info_;

public:
    Job(int id,
        std::string owner,
        std::string executable,
        std::vector<std::string> arguments,
        int requested_cpus,
        int requested_memory,
        int priority,
        int64_t time_limit_ms = 0,
        int max_retries = 0,
        int requested_gpus = 0,
        std::string required_partition = "",
        std::vector<std::string> required_features = {});

    // Getters
    int get_id() const;
    const std::string& get_owner() const;
    const std::string& get_executable() const;
    const std::vector<std::string>& get_arguments() const;

    int get_requested_cpus() const;
    int get_requested_memory() const;
    int get_requested_gpus() const;
    int get_priority() const;
    void boost_priority(int delta);
    int64_t get_time_limit_ms() const;
    void set_time_limit_ms(int64_t time_limit_ms);

    // Placement constraint getters/setters
    const std::string& get_required_partition() const;
    void set_required_partition(std::string partition);
    const std::vector<std::string>& get_required_features() const;
    void add_required_feature(std::string feature);

    JobState get_state() const;

    // Execution metadata getters
    pid_t get_pid() const;
    int get_assigned_node_id() const;
    uint64_t get_dispatch_epoch() const;
    bool is_active_epoch(uint64_t epoch) const;
    int get_exit_code() const;
    int64_t get_elapsed_time_ms() const;

    // Retry & failure diagnostic getters
    int get_retry_count() const;
    int get_max_retries() const;
    bool can_retry() const;
    const FailureInfo& get_failure_info() const;

    // Execution accounting hooks
    void record_launch(pid_t pid, int node_id);
    void record_completion(int exit_code);
    void record_failure(const FailureInfo& failure);
    void record_hold(const FailureInfo& failure);

    // Recovery hook: resets runtime metadata, increments retry_count, transitions HELD -> IDLE
    bool prepare_retry();

    // Lifecycle state transitions
    bool transition_to(JobState new_state);

    // Semantic transition helpers
    bool mark_running();
    bool mark_completed();
    bool mark_failed();
    bool hold();
    bool release();
    bool cancel();
};
