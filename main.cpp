#include <hpx/hpx_main.hpp>
#include <hpx/future.hpp>
#include <hpx/thread.hpp>
#include <hpx/runtime_local/runtime_local.hpp>

#include "job.h"
#include "job_state.h"
#include "resource.h"
#include "node.h"
#include "job_queue.h"
#include "scheduler.h"
#include "executor.h"
#include "job_monitor.h"
#include "failure_detector.h"
#include "recovery_manager.h"
#include "workload_profiler.h"

#include <iostream>
#include <memory>
#include <vector>
#include <chrono>
#include <unordered_map>

void print_cluster_state(const Scheduler& scheduler,
                         const JobQueue& queue,
                         const JobMonitor& monitor,
                         const std::vector<std::shared_ptr<Job>>& held_jobs) {
    std::cout << "\n--- Cluster Status ---\n";
    std::cout << "Nodes:\n";
    for (const auto& node : scheduler.get_nodes()) {
        std::cout << "  " << node->to_string_summary() << "\n";
    }
    std::cout << "Active Executing Jobs in Monitor: " << monitor.active_job_count() << "\n";
    for (const auto& tracked : monitor.get_tracked_jobs()) {
        std::cout << "  -> [Job " << tracked.job->get_id() << "] PID: "
                  << tracked.job->get_pid() << " on Node " << tracked.node->get_name()
                  << " (" << tracked.job->get_elapsed_time_ms() << "ms elapsed)\n";
    }
    std::cout << "Pending Queue (" << queue.size() << " jobs):\n";
    for (const auto& job : queue.get_jobs()) {
        std::cout << "  [Job " << job->get_id() << "] "
                  << "Owner: " << job->get_owner() << " | "
                  << "Priority: " << job->get_priority() << " | "
                  << "CPUs: " << job->get_requested_cpus() << " | "
                  << "Memory: " << job->get_requested_memory() << "MB | "
                  << "Exec: " << job->get_executable() << " | "
                  << "State: " << to_string(job->get_state()) << "\n";
    }
    std::cout << "Quarantined (HELD) Jobs: " << held_jobs.size() << "\n";
    std::cout << "----------------------\n\n";
}

int main() {
    std::cout << "=========================================================\n";
    std::cout << "  Aegis Scheduler (HPX Runtime) - Diagnosis & Recovery   \n";
    std::cout << "=========================================================\n";
    std::cout << "HPX Worker OS Threads: " << hpx::get_num_worker_threads() << "\n\n";

    // 1. Initialize Heterogeneous Compute Nodes (CPU, Memory, GPU, Partition, Features)
    auto node1 = std::make_shared<Node>(1, "cpu-node-01", 4, 8192, 0, "cpu", std::vector<std::string>{"avx2"});
    auto node2 = std::make_shared<Node>(2, "gpu-node-01", 8, 16384, 2, "gpu", std::vector<std::string>{"avx512", "a100"});

    Scheduler scheduler(SchedulingPolicy::BEST_FIT);
    scheduler.add_node(node1);
    scheduler.add_node(node2);

    Executor executor;
    JobMonitor monitor;
    RecoveryManager recovery_manager;
    WorkloadProfiler profiler;
    JobQueue queue;

    std::vector<std::shared_ptr<Job>> all_jobs;
    std::unordered_map<int, std::shared_ptr<Job>> job_registry;
    std::vector<std::shared_ptr<Job>> held_jobs;
    std::vector<std::shared_ptr<Job>> operator_held_jobs;
    std::vector<RecoveryRecord> recovery_history;

    // 2. Submit Workloads
    // Case 1: GPU + Feature-constrained workload (requires 1 GPU + "a100" feature in "gpu" partition)
    auto job1 = std::make_shared<Job>(
        1, "alice", "/bin/echo", std::vector<std::string>{"GPU training task finished cleanly"},
        2, 2048, 50, 0, 0, 1, "gpu", std::vector<std::string>{"a100"}
    );

    // Case 2: Application-level failure (/bin/false -> exit 1 -> FAILED, unrecoverable)
    auto job2 = std::make_shared<Job>(
        2, "bob", "/bin/false", std::vector<std::string>{}, 1, 1024, 40
    );

    // Case 3: Missing binary (/usr/bin/non_existent_binary_xyz -> exit 127 -> HELD, kept held)
    auto job3 = std::make_shared<Job>(
        3, "carol", "/usr/bin/non_existent_binary_xyz", std::vector<std::string>{}, 1, 1024, 30, 0, 2
    );

    // Case 4: Self-healing timeout (/bin/sleep 1 with initial 450ms limit, max_retries = 2)
    // Attempt 0 (450ms) -> TIMEOUT -> HELD -> bump to 900ms
    // Attempt 1 (900ms) -> TIMEOUT -> HELD -> bump to 1800ms
    // Attempt 2 (1800ms) -> COMPLETED
    auto job4 = std::make_shared<Job>(
        4, "dave", "/bin/sleep", std::vector<std::string>{"1"}, 1, 1024, 20, 450, 2
    );

    all_jobs = {job1, job2, job3, job4};
    for (const auto& j : all_jobs) {
        job_registry[j->get_id()] = j;
        queue.submit(j);
    }

    print_cluster_state(scheduler, queue, monitor, held_jobs);

    // 3. HPX Asynchronous Scheduler, Monitor & Recovery Event Loop
    int iteration = 1;
    while (!queue.empty() || monitor.has_active_jobs() || !held_jobs.empty()) {
        std::cout << ">>> Iteration " << iteration++ << " <<<\n";

        // Step A: Schedule waiting jobs (with proactive sizing + priority aging) and launch via HPX
        if (!queue.empty()) {
            for (const auto& j : queue.get_jobs()) {
                if (profiler.apply_proactive_sizing(*j)) {
                    std::cout << "Profiler: Proactively bumped [Job " << j->get_id()
                              << "] time limit to " << j->get_time_limit_ms() << "ms\n";
                }
            }
            auto allocations = scheduler.schedule_cycle(queue, 1000 /* backfill slack ms */);
            queue.age_jobs(1); // Prevent starvation of remaining queued jobs
            if (!allocations.empty()) {
                std::cout << "Scheduler Cycle: Placed " << allocations.size() << " job(s):\n";

                std::vector<hpx::future<std::pair<Allocation, LaunchResult>>> launch_futures;
                launch_futures.reserve(allocations.size());

                for (const auto& alloc : allocations) {
                    launch_futures.push_back(
                        hpx::async([&executor, alloc]() {
                            LaunchResult res = executor.launch(alloc);
                            return std::make_pair(alloc, res);
                        })
                    );
                }

                // Wait cooperatively on all HPX launch tasks
                auto completed_launches = hpx::when_all(std::move(launch_futures)).get();
                for (auto& fut : completed_launches) {
                    auto [alloc, launch_res] = fut.get();
                    if (launch_res.success) {
                        monitor.track(alloc);
                        std::cout << "  -> Launched [Job " << alloc.job->get_id() << "] "
                                  << "on [" << alloc.node->get_name() << "] (PID " << launch_res.pid
                                  << ", Attempt #" << alloc.job->get_retry_count() << ")\n";
                    } else {
                        std::cout << "  -> Launch failed for [Job " << alloc.job->get_id() << "]: "
                                  << launch_res.message << "\n";
                    }
                }
            }
        }

        // Step B: Cooperative HPX sleep (yields HPX worker thread without blocking OS pool)
        hpx::this_thread::sleep_for(std::chrono::milliseconds(250));

        // Step C: Poll JobMonitor asynchronously via HPX task
        auto events = hpx::async([&monitor]() {
            return monitor.poll();
        }).get();

        if (!events.empty()) {
            std::cout << "Monitor Events Detected (" << events.size() << "):\n";
            for (const auto& event : events) {
                std::cout << "  " << event.to_string_summary() << "\n";
                auto it = job_registry.find(event.job_id);
                if (it != job_registry.end()) {
                    profiler.record_outcome(*it->second);
                    if ((event.type == MonitoringEventType::HELD ||
                         event.type == MonitoringEventType::TIMEOUT) &&
                        it->second->get_state() == JobState::HELD) {
                        held_jobs.push_back(it->second);
                    }
                }
            }
        }

        // Step D: Run Diagnosis & Recovery asynchronously via HPX task
        if (!held_jobs.empty()) {
            auto records = hpx::async([&recovery_manager, &held_jobs, &queue]() {
                return recovery_manager.process_held_jobs(held_jobs, queue);
            }).get();

            if (!records.empty()) {
                std::cout << "Recovery Actions (" << records.size() << "):\n";
                for (const auto& rec : records) {
                    std::cout << "  " << rec.to_string_summary() << "\n";
                    recovery_history.push_back(rec);
                    if (rec.disposition == RecoveryDisposition::KEPT_HELD) {
                        auto it = job_registry.find(rec.job_id);
                        if (it != job_registry.end()) {
                            operator_held_jobs.push_back(it->second);
                        }
                    }
                }
            }
            // Jobs marked KEPT_HELD now await operator intervention
            held_jobs.clear();
        }

        print_cluster_state(scheduler, queue, monitor, operator_held_jobs);
    }

    // 4. Print Final Job Diagnostics & Recovery Summary
    std::cout << "=========================================================\n";
    std::cout << "       Final Job Diagnostics & Recovery Report           \n";
    std::cout << "=========================================================\n";
    for (const auto& job : all_jobs) {
        std::cout << "[Job " << job->get_id() << " - " << job->get_owner() << "]\n"
                  << "  Command: " << job->get_executable() << "\n"
                  << "  Final State: " << to_string(job->get_state()) << "\n"
                  << "  Retries Used: " << job->get_retry_count() << "/" << job->get_max_retries() << "\n"
                  << "  Last Runtime: " << job->get_elapsed_time_ms() << "ms\n";
        const auto& fi = job->get_failure_info();
        if (fi.has_failed()) {
            std::cout << "  Failure Classification: " << to_string(fi.type) << "\n"
                      << "  Failure Diagnostic Reason: " << fi.reason << "\n";
        } else {
            std::cout << "  Outcome: Clean Success (Exit Code 0)\n";
        }
        std::cout << "---------------------------------------------------------\n";
    }

    return 0;
}
