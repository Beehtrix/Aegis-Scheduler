#include "job.h"
#include "job_state.h"
#include "resource.h"
#include "node.h"
#include "job_queue.h"
#include "scheduler.h"
#include "executor.h"
#include "job_monitor.h"
#include "failure_detector.h"

#include <iostream>
#include <memory>
#include <vector>
#include <thread>
#include <chrono>

void print_cluster_state(const Scheduler& scheduler, const JobQueue& queue, const JobMonitor& monitor) {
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
    std::cout << "----------------------\n\n";
}

int main() {
    std::cout << "=========================================================\n";
    std::cout << "  Aegis Scheduler - Failure Detection & Diagnosis Demo   \n";
    std::cout << "=========================================================\n";

    // 1. Initialize Compute Nodes
    auto node1 = std::make_shared<Node>(1, "compute-node-01", 4, 8192); // 4 CPUs, 8GB RAM
    auto node2 = std::make_shared<Node>(2, "compute-node-02", 4, 8192); // 4 CPUs, 8GB RAM

    Scheduler scheduler;
    scheduler.add_node(node1);
    scheduler.add_node(node2);

    Executor executor;
    JobMonitor monitor;
    JobQueue queue;

    std::vector<std::shared_ptr<Job>> all_jobs;

    // 2. Submit Diverse Workloads Demonstrating Failure Classification:

    // Case 1: Clean successful completion (exit code 0)
    auto job1 = std::make_shared<Job>(
        1, "alice", "/bin/echo", std::vector<std::string>{"Simulation finished cleanly"}, 1, 1024, 50
    );

    // Case 2: Application-level failure (non-zero exit code e.g. /bin/false exit 1)
    auto job2 = std::make_shared<Job>(
        2, "bob", "/bin/false", std::vector<std::string>{}, 1, 1024, 40
    );

    // Case 3: Missing binary / Execution environment error (exit 127) -> Moves to HELD state
    auto job3 = std::make_shared<Job>(
        3, "carol", "/usr/bin/non_existent_binary_xyz", std::vector<std::string>{}, 1, 1024, 30
    );

    // Case 4: Wall-clock timeout exceeded -> Process SIGKILLed, moves to HELD state
    // Runs sleep 5 with a 600ms time limit
    auto job4 = std::make_shared<Job>(
        4, "dave", "/bin/sleep", std::vector<std::string>{"5"}, 1, 1024, 20, 600 /* 600ms limit */
    );

    all_jobs.push_back(job1);
    all_jobs.push_back(job2);
    all_jobs.push_back(job3);
    all_jobs.push_back(job4);

    std::cout << "Submitting test workloads to JobQueue...\n";
    for (const auto& j : all_jobs) {
        queue.submit(j);
    }

    print_cluster_state(scheduler, queue, monitor);

    // 3. Scheduler & Monitor Event Loop
    int iteration = 1;
    while (!queue.empty() || monitor.has_active_jobs()) {
        std::cout << ">>> Iteration " << iteration++ << " <<<\n";

        // Step A: Schedule waiting jobs from queue
        if (!queue.empty()) {
            auto allocations = scheduler.schedule_cycle(queue);
            if (!allocations.empty()) {
                std::cout << "Scheduler Cycle: Placed " << allocations.size() << " job(s):\n";
                for (const auto& alloc : allocations) {
                    LaunchResult launch_res = executor.launch(alloc);
                    if (launch_res.success) {
                        monitor.track(alloc);
                        std::cout << "  -> Launched [Job " << alloc.job->get_id() << "] "
                                  << "on [" << alloc.node->get_name() << "] (PID " << launch_res.pid << ")\n";
                    }
                }
            }
        }

        // Step B: Sleep briefly to simulate tick
        std::this_thread::sleep_for(std::chrono::milliseconds(250));

        // Step C: Poll JobMonitor non-blockingly for completion and failure events
        auto events = monitor.poll();
        if (!events.empty()) {
            std::cout << "Monitor Events Detected (" << events.size() << "):\n";
            for (const auto& event : events) {
                std::cout << "  " << event.to_string_summary() << "\n";
            }
        }

        print_cluster_state(scheduler, queue, monitor);
    }

    // 4. Print Final Job Diagnostics Summary
    std::cout << "=========================================================\n";
    std::cout << "          Final Job Failure & Diagnostic Report          \n";
    std::cout << "=========================================================\n";
    for (const auto& job : all_jobs) {
        std::cout << "[Job " << job->get_id() << " - " << job->get_owner() << "]\n"
                  << "  Command: " << job->get_executable() << "\n"
                  << "  Final State: " << to_string(job->get_state()) << "\n"
                  << "  Runtime: " << job->get_elapsed_time_ms() << "ms\n";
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
