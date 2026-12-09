#include "cluster_engine.h"
#include "state_store.h"
#include <signal.h>
#include <sstream>
#include <algorithm>

ClusterEngine::ClusterEngine(SchedulingPolicy policy)
    : scheduler_(policy),
      next_job_id_(1) {
    topology_ = HwlocTopology::discover();
}

void ClusterEngine::append_log(const std::string& entry) {
    event_log_.push_back(entry);
    if (event_log_.size() > 200) {
        event_log_.erase(event_log_.begin());
    }
}

void ClusterEngine::init_default_cluster(bool include_simulated_gpu_node) {
    std::lock_guard<std::mutex> lock(mutex_);
    topology_ = HwlocTopology::discover();

    auto host_node = HwlocTopology::create_host_node(1, "local", 0);
    scheduler_.add_node(host_node);
    append_log("Registered hwloc host node: " + host_node->get_name() +
               " (" + std::to_string(host_node->get_resource().get_total_cpus()) + " CPUs, " +
               std::to_string(host_node->get_resource().get_total_memory()) + " MB)");

    if (include_simulated_gpu_node) {
        auto gpu_node = std::make_shared<Node>(
            2, "gpu-node-01", 8, 16384, 2, "gpu",
            std::vector<std::string>{"avx512", "a100"}
        );
        scheduler_.add_node(gpu_node);
        append_log("Registered GPU compute node: gpu-node-01 (8 CPUs, 16384 MB, 2 GPUs)");
    }
}

void ClusterEngine::add_node(std::shared_ptr<Node> node) {
    std::lock_guard<std::mutex> lock(mutex_);
    scheduler_.add_node(std::move(node));
}

int ClusterEngine::submit_job(const std::string& owner,
                              const std::string& executable,
                              const std::vector<std::string>& arguments,
                              int cpus,
                              int memory_mb,
                              int gpus,
                              int priority,
                              int64_t time_limit_ms,
                              int max_retries,
                              const std::string& required_partition,
                              const std::vector<std::string>& required_features) {
    std::lock_guard<std::mutex> lock(mutex_);
    int id = next_job_id_++;
    auto job = std::make_shared<Job>(
        id, owner, executable, arguments,
        cpus, memory_mb, priority,
        time_limit_ms, max_retries,
        gpus, required_partition, required_features
    );

    if (profiler_.apply_proactive_sizing(*job)) {
        std::ostringstream oss;
        oss << "Profiler: Proactively bumped Job " << id
            << " time limit to " << job->get_time_limit_ms() << "ms";
        append_log(oss.str());
    }

    all_jobs_.push_back(job);
    job_registry_[id] = job;
    queue_.submit(job);

    std::ostringstream oss;
    oss << "Submitted Job " << id << " (" << executable
        << ", C=" << cpus << " M=" << memory_mb << "MB G=" << gpus << " P=" << priority << ")";
    append_log(oss.str());
    return id;
}

bool ClusterEngine::hold_job(int job_id) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = job_registry_.find(job_id);
    if (it == job_registry_.end()) return false;
    auto& job = it->second;
    if (job->get_state() != JobState::IDLE) return false;

    queue_.remove(job_id);
    if (job->hold()) {
        append_log("Operator: Placed Job " + std::to_string(job_id) + " on HOLD");
        return true;
    }
    return false;
}

bool ClusterEngine::release_job(int job_id) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = job_registry_.find(job_id);
    if (it == job_registry_.end()) return false;
    auto& job = it->second;
    if (job->get_state() != JobState::HELD) return false;

    if (job->release()) {
        queue_.submit(job);
        append_log("Operator: Released Job " + std::to_string(job_id) + " back to IDLE queue");
        return true;
    }
    return false;
}

int ClusterEngine::release_all_held() {
    std::lock_guard<std::mutex> lock(mutex_);
    int count = 0;
    for (auto& job : all_jobs_) {
        if (job && job->get_state() == JobState::HELD) {
            if (job->release()) {
                queue_.submit(job);
                ++count;
            }
        }
    }
    if (count > 0) {
        append_log("Operator: Released " + std::to_string(count) + " HELD job(s) back to IDLE queue");
    }
    return count;
}

bool ClusterEngine::cancel_job(int job_id) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = job_registry_.find(job_id);
    if (it == job_registry_.end()) return false;
    auto& job = it->second;

    JobState st = job->get_state();
    if (st == JobState::IDLE) {
        queue_.remove(job_id);
        job->cancel();
        append_log("Operator: Canceled queued Job " + std::to_string(job_id));
        return true;
    }
    if (st == JobState::HELD) {
        job->cancel();
        append_log("Operator: Canceled HELD Job " + std::to_string(job_id));
        return true;
    }
    if (st == JobState::RUNNING && job->get_pid() > 0) {
        kill(job->get_pid(), SIGTERM);
        append_log("Operator: Sent SIGTERM to running Job " + std::to_string(job_id));
        return true;
    }
    return false;
}

bool ClusterEngine::set_node_state(int node_id, NodeState state) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& node : scheduler_.get_nodes()) {
        if (node && node->get_id() == node_id) {
            node->set_state(state);
            append_log("Node " + node->get_name() + " state set to " + to_string(state));
            return true;
        }
    }
    return false;
}

void ClusterEngine::set_policy(SchedulingPolicy policy) {
    std::lock_guard<std::mutex> lock(mutex_);
    scheduler_.set_policy(policy);
    std::string pname = (policy == SchedulingPolicy::FIRST_FIT) ? "FIRST_FIT" :
                        (policy == SchedulingPolicy::BEST_FIT)  ? "BEST_FIT"  : "LEAST_LOADED";
    append_log("Scheduler policy switched to " + pname);
}

SchedulingPolicy ClusterEngine::get_policy() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return scheduler_.get_policy();
}

std::vector<Allocation> ClusterEngine::schedule_and_launch_step(int64_t backfill_slack_ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (queue_.empty()) {
        return {};
    }

    for (const auto& j : queue_.get_jobs()) {
        if (profiler_.apply_proactive_sizing(*j)) {
            append_log("Profiler: Adjusted Job " + std::to_string(j->get_id()) +
                       " time limit to " + std::to_string(j->get_time_limit_ms()) + "ms");
        }
    }

    int64_t effective_slack = (backfill_slack_ms >= 0)
                                  ? backfill_slack_ms
                                  : monitor_.estimate_min_remaining_ms();
    auto allocations = scheduler_.schedule_cycle(queue_, effective_slack);
    queue_.age_jobs(1);

    std::vector<Allocation> launched;
    for (const auto& alloc : allocations) {
        LaunchResult res = executor_.launch(alloc);
        if (res.success) {
            monitor_.track(alloc);
            launched.push_back(alloc);
            std::ostringstream oss;
            oss << "Launched Job " << alloc.job->get_id()
                << " on " << alloc.node->get_name()
                << " (PID " << res.pid << ", Attempt #" << alloc.job->get_retry_count() << ")";
            append_log(oss.str());
        } else {
            append_log("Launch failed for Job " + std::to_string(alloc.job->get_id()) + ": " + res.message);
        }
    }
    return launched;
}

std::vector<MonitoringEvent> ClusterEngine::poll_and_recover_step() {
    std::lock_guard<std::mutex> lock(mutex_);
    auto events = monitor_.poll();

    for (const auto& ev : events) {
        append_log(ev.to_string_summary());
        auto it = job_registry_.find(ev.job_id);
        if (it != job_registry_.end()) {
            profiler_.record_outcome(*it->second);
            if ((ev.type == MonitoringEventType::HELD ||
                 ev.type == MonitoringEventType::TIMEOUT) &&
                it->second->get_state() == JobState::HELD) {
                newly_held_jobs_.push_back(it->second);
            }
        }
    }

    if (!newly_held_jobs_.empty()) {
        auto records = recovery_manager_.process_held_jobs(newly_held_jobs_, queue_);
        for (const auto& rec : records) {
            append_log(rec.to_string_summary());
        }
        newly_held_jobs_.clear();
    }

    return events;
}

bool ClusterEngine::has_pending_or_active() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return !queue_.empty() || monitor_.has_active_jobs();
}

bool ClusterEngine::save_state(const std::string& prefix) const {
    std::lock_guard<std::mutex> lock(mutex_);
    bool ok1 = StateStore::save_profiler(prefix + ".profiler", profiler_.get_all_stats());
    bool ok2 = StateStore::save_jobs(prefix + ".jobs", all_jobs_);
    return ok1 && ok2;
}

bool ClusterEngine::load_state(const std::string& prefix) {
    std::lock_guard<std::mutex> lock(mutex_);
    bool ok_prof = StateStore::load_profiler(prefix + ".profiler", profiler_);
    auto loaded_jobs = StateStore::load_jobs(prefix + ".jobs");
    int max_id = next_job_id_ - 1;
    for (const auto& j : loaded_jobs) {
        if (!j) continue;
        if (job_registry_.find(j->get_id()) != job_registry_.end()) continue;
        all_jobs_.push_back(j);
        job_registry_[j->get_id()] = j;
        if (j->get_state() == JobState::IDLE) {
            queue_.submit(j);
        }
        if (j->get_id() > max_id) max_id = j->get_id();
    }
    next_job_id_ = max_id + 1;
    if (ok_prof || !loaded_jobs.empty()) {
        append_log("StateStore: Loaded " + std::to_string(loaded_jobs.size()) + " job(s) from " + prefix);
        return true;
    }
    return false;
}

HardwareTopology ClusterEngine::get_topology() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return topology_;
}

std::vector<std::shared_ptr<Node>> ClusterEngine::get_nodes() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return scheduler_.get_nodes();
}

std::vector<std::shared_ptr<Job>> ClusterEngine::get_all_jobs() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return all_jobs_;
}

std::vector<std::string> ClusterEngine::get_recent_logs(size_t max_lines) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (event_log_.size() <= max_lines) {
        return event_log_;
    }
    return std::vector<std::string>(event_log_.end() - max_lines, event_log_.end());
}

std::unordered_map<std::string, WorkloadStats> ClusterEngine::get_profiler_snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return profiler_.get_all_stats();
}

size_t ClusterEngine::pending_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return queue_.size();
}

size_t ClusterEngine::active_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return monitor_.active_job_count();
}

size_t ClusterEngine::held_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    size_t count = 0;
    for (const auto& j : all_jobs_) {
        if (j && j->get_state() == JobState::HELD) ++count;
    }
    return count;
}
