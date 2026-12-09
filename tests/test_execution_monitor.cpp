#include "executor.h"
#include "job_monitor.h"
#include "scheduler.h"
#include "test_common.h"
#include <chrono>
#include <iostream>
#include <memory>
#include <thread>

int main() {
    auto node = std::make_shared<Node>(1, "test-node", 4, 8192);
    Scheduler scheduler;
    scheduler.add_node(node);

    JobQueue queue;
    auto ok_job = std::make_shared<Job>(1, "alice", "/bin/true", std::vector<std::string>{}, 2, 2048, 10);
    auto fail_job = std::make_shared<Job>(2, "bob", "/bin/false", std::vector<std::string>{}, 1, 1024, 5);
    queue.submit(ok_job);
    queue.submit(fail_job);

    auto allocs = scheduler.schedule_cycle(queue);
    AEGIS_CHECK(allocs.size() == 2);
    AEGIS_CHECK(node->get_resource().get_available_cpus() == 1);

    Executor executor;
    JobMonitor monitor;
    for (const auto& alloc : allocs) {
        auto launch = executor.launch(alloc);
        AEGIS_CHECK(launch.success);
        AEGIS_CHECK(launch.pid > 0);
        monitor.track(alloc);
    }

    int guard = 0;
    while (monitor.has_active_jobs() && guard++ < 50) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        monitor.poll();
    }

    AEGIS_CHECK(!monitor.has_active_jobs());
    AEGIS_CHECK(ok_job->get_state() == JobState::COMPLETED);
    AEGIS_CHECK(ok_job->get_exit_code() == 0);
    AEGIS_CHECK(fail_job->get_state() == JobState::FAILED);
    AEGIS_CHECK(fail_job->get_exit_code() == 1);

    // Verify all node resources reclaimed
    AEGIS_CHECK(node->get_resource().get_available_cpus() == 4);
    AEGIS_CHECK(node->get_resource().get_available_memory() == 8192);

    std::cout << "test_execution_monitor passed\n";
    return 0;
}
