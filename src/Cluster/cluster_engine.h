#pragma once

#include "job.h"
#include "node.h"
#include "job_queue.h"
#include "scheduler.h"
#include "executor.h"
#include "job_monitor.h"
#include "failure_detector.h"
#include "recovery_manager.h"
#include "workload_profiler.h"
#include "hwloc_topology.h"

#include <vector>
#include <memory>
#include <string>
#include <unordered_map>
#include <mutex>

/**
 * @brief Unified, thread-safe orchestrator for the Aegis Scheduler engine.
 * 
 * Coordinates JobQueue, Scheduler, Executor, JobMonitor, FailureDetector,
 * RecoveryManager, WorkloadProfiler, and HwlocTopology behind a single
 * control-plane API used by CLI, TUI, and automated demos.
 */
class ClusterEngine {
private:
    mutable std::mutex mutex_;

    HardwareTopology topology_;
    Scheduler scheduler_;
    JobQueue queue_;
    Executor executor_;
    JobMonitor monitor_;
    RecoveryManager recovery_manager_;
    WorkloadProfiler profiler_;

    int next_job_id_;
    std::vector<std::shared_ptr<Job>> all_jobs_;
    std::unordered_map<int, std::shared_ptr<Job>> job_registry_;
    std::vector<std::shared_ptr<Job>> newly_held_jobs_;
    std::vector<std::string> event_log_;

    void append_log(const std::string& entry);

public:
    explicit ClusterEngine(SchedulingPolicy policy = SchedulingPolicy::BEST_FIT);

    /**
     * @brief Discovers host hardware via hwloc and registers the local compute node
     * along with an optional secondary GPU compute node for heterogeneous demos.
     */
    void init_default_cluster(bool include_simulated_gpu_node = true);

    void add_node(std::shared_ptr<Node> node);

    // Job Submission & Operator Controls
    int submit_job(const std::string& owner,
                   const std::string& executable,
                   const std::vector<std::string>& arguments,
                   int cpus,
                   int memory_mb,
                   int gpus = 0,
                   int priority = 10,
                   int64_t time_limit_ms = 0,
                   int max_retries = 0,
                   const std::string& required_partition = "",
                   const std::vector<std::string>& required_features = {});

    bool hold_job(int job_id);
    bool release_job(int job_id);
    int release_all_held();
    bool cancel_job(int job_id);

    // Node & Policy Controls
    bool set_node_state(int node_id, NodeState state);
    void set_policy(SchedulingPolicy policy);
    SchedulingPolicy get_policy() const;

    // Single scheduling + launch + monitor + recovery cycle
    // If backfill_slack_ms < 0, dynamically estimates slack from active running jobs.
    std::vector<Allocation> schedule_and_launch_step(int64_t backfill_slack_ms = -1);
    std::vector<MonitoringEvent> poll_and_recover_step();

    bool has_pending_or_active() const;

    // Persistence (StateStore)
    bool save_state(const std::string& prefix = "aegis_state") const;
    bool load_state(const std::string& prefix = "aegis_state");

    // Thread-safe Snapshot Accessors for CLI / TUI
    HardwareTopology get_topology() const;
    std::vector<std::shared_ptr<Node>> get_nodes() const;
    std::vector<std::shared_ptr<Job>> get_all_jobs() const;
    std::vector<std::string> get_recent_logs(size_t max_lines = 50) const;
    std::unordered_map<std::string, WorkloadStats> get_profiler_snapshot() const;
    size_t pending_count() const;
    size_t active_count() const;
    size_t held_count() const;
};
