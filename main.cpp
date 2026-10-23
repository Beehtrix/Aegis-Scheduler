#include "job.h"
#include "job_state.h"
#include "resource.h"
#include "node.h"
#include "job_queue.h"
#include "scheduler.h"
#include "executor.h"
#include "job_monitor.h"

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
    std::cout << "   Aegis Scheduler - Concurrent Execution & Monitoring   \n";
    std::cout << "=========================================================\n";

    // 1. Initialize Compute Nodes
    auto node1 = std::make_shared<Node>(1, "compute-node-01", 4, 8192); // 4 CPUs, 8GB RAM
    auto node2 = std::make_shared<Node>(2, "compute-node-02", 2, 4096); // 2 CPUs, 4GB RAM

    Scheduler scheduler;
    scheduler.add_node(node1);
    scheduler.add_node(node2);

    Executor executor;
    JobMonitor monitor;
    JobQueue queue;

    // 2. Submit Workloads
    // Job 1: Long sleep workload
    auto job1 = std::make_shared<Job>(
        1, "alice", "/bin/sleep", std::vector<std::string>{"2"}, 2, 2048, 50
    );

    // Job 2: Fast echo workload
    auto job2 = std::make_shared<Job>(
        2, "izaaan", "/bin/echo", std::vector<std::string>{"Aegis parallel task finished"}, 1, 1024, 40
    );

    // Job 3: Medium sleep workload on node 2
    auto job3 = std::make_shared<Job>(
        3, "bob", "/bin/sleep", std::vector<std::string>{"1"}, 2, 2048, 30
    );

    // Job 4: Failing workload (exit code 1)
    auto job4 = std::make_shared<Job>(
        4, "charlie", "/bin/false", std::vector<std::string>{}, 1, 1024, 20
    );

    // Job 5: Large job that initially cannot fit, requiring resources to be reclaimed
    auto job5 = std::make_shared<Job>(
        5, "dave", "/bin/sleep", std::vector<std::string>{"1"}, 4, 4096, 10
    );

    std::cout << "Submitting 5 workloads to JobQueue...\n";
    queue.submit(job1);
    queue.submit(job2);
    queue.submit(job3);
    queue.submit(job4);
    queue.submit(job5);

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
                    } else {
                        std::cerr << "  -> Failed to launch [Job " << alloc.job->get_id() << "]: "
                                  << launch_res.message << "\n";
                    }
                }
            }
        }

        // Step B: Sleep briefly to simulate event loop tick
        std::this_thread::sleep_for(std::chrono::milliseconds(300));

        // Step C: Poll JobMonitor non-blockingly for completion events
        auto events = monitor.poll();
        if (!events.empty()) {
            std::cout << "Monitor Events Detected (" << events.size() << "):\n";
            for (const auto& event : events) {
                std::cout << "  " << event.to_string_summary() << "\n";
            }
        }

        print_cluster_state(scheduler, queue, monitor);
    }

    std::cout << "=========================================================\n";
    std::cout << "All jobs processed successfully through lifecycle.\n";
    std::cout << "=========================================================\n";

    return 0;
}
